#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "nvs_flash.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "mqtt_client.h"
#include "cJSON.h"

#define TRIG 5
#define ECHO 18
#define IR 19
#define LED_VERTE 25
#define LED_ROUGE 26

#define BROKER "mqtt://broker.hivemq.com:1883"
#define PREFIX "iot/groupe2/parking/wael"

enum { INCONNU, LIBRE, OCCUPEE, INCOHERENT };
const char *noms[] = {"INCONNU", "LIBRE", "OCCUPEE", "INCOHERENT"};

/* parametres modifiables par MQTT (/config/set) */
float seuil_cm = 20;
int confirm_n = 3;
int periode_ms = 1000;

/* mode et barriere simulee (LED verte) */
int mode_manuel = 0;
int barriere = 0;

esp_mqtt_client_handle_t client = NULL;
volatile int mqtt_ok = 0;
volatile int state_a_publier = 1;

typedef struct {
    char sujet;       /* 'c' = /cmd, 'g' = /config/set */
    char data[200];
} commande_t;

QueueHandle_t file_cmd;

static void publier(const char *sujet, const char *msg, int qos, int retain)
{
    if (mqtt_ok) esp_mqtt_client_publish(client, sujet, msg, 0, qos, retain);
}

static void alerte(const char *type, const char *etat, const char *cause)
{
    char msg[200];
    snprintf(msg, sizeof(msg), "{\"type\":\"%s\",\"etat\":\"%s\",\"cause\":\"%s\"}", type, etat, cause);
    printf("ALERTE %s\n", msg);
    publier(PREFIX "/alerts", msg, 1, 0);
}

static void publier_state(int confirme)
{
    char msg[240];
    snprintf(msg, sizeof(msg),
        "{\"etat\":\"%s\",\"mode\":\"%s\",\"barriere\":\"%s\",\"seuil_cm\":%.1f,\"confirm_n\":%d,\"periode_ms\":%d}",
        noms[confirme], mode_manuel ? "MANUEL" : "AUTO", barriere ? "OUVERTE" : "FERMEE",
        seuil_cm, confirm_n, periode_ms);
    publier(PREFIX "/state", msg, 1, 1);
}

static void mqtt_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    esp_mqtt_event_handle_t ev = data;

    if (id == MQTT_EVENT_CONNECTED) {
        printf("MQTT connecte\n");
        mqtt_ok = 1;
        state_a_publier = 1;
        esp_mqtt_client_publish(client, PREFIX "/status", "online", 0, 1, 1);
        esp_mqtt_client_subscribe(client, PREFIX "/cmd", 1);
        esp_mqtt_client_subscribe(client, PREFIX "/config/set", 1);
    }
    if (id == MQTT_EVENT_DISCONNECTED) {
        printf("MQTT deconnecte\n");
        mqtt_ok = 0;
    }
    if (id == MQTT_EVENT_DATA) {
        commande_t c;
        memset(&c, 0, sizeof(c));
        int fin_cmd = (ev->topic_len >= 4 && strncmp(ev->topic + ev->topic_len - 4, "/cmd", 4) == 0);
        c.sujet = fin_cmd ? 'c' : 'g';
        int n = ev->data_len < (int)sizeof(c.data) - 1 ? ev->data_len : (int)sizeof(c.data) - 1;
        memcpy(c.data, ev->data, n);
        xQueueSend(file_cmd, &c, 0);
    }
}

static void mqtt_init(void)
{
    esp_mqtt_client_config_t cfg = {
        .broker.address.uri = BROKER,
        .credentials.client_id = "parking_wael_esp32",
        .session.keepalive = 15,
        .session.last_will.topic = PREFIX "/status",
        .session.last_will.msg = "offline",
        .session.last_will.qos = 1,
        .session.last_will.retain = 1,
    };
    client = esp_mqtt_client_init(&cfg);
    esp_mqtt_client_register_event(client, ESP_EVENT_ANY_ID, mqtt_event, NULL);
    esp_mqtt_client_start(client);
}

static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) esp_wifi_connect();
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) esp_wifi_connect();
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        printf("WiFi connecte\n");
        if (client == NULL) mqtt_init();
    }
}

static void wifi_init(void)
{
    nvs_flash_init();
    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL);

    wifi_config_t wc = { .sta = { .ssid = "Wokwi-GUEST", .password = "", .channel = 6 } };
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    esp_wifi_start();
}

float mesurer(void)
{
    gpio_set_level(TRIG, 1);
    esp_rom_delay_us(10);
    gpio_set_level(TRIG, 0);

    int64_t t = esp_timer_get_time();
    while (gpio_get_level(ECHO) == 0)
        if (esp_timer_get_time() - t > 5000) return -1;

    int64_t debut = esp_timer_get_time();
    while (gpio_get_level(ECHO) == 1)
        if (esp_timer_get_time() - debut > 30000) return -1;

    return (esp_timer_get_time() - debut) * 0.0343 / 2;
}

int decider(float d, int obstacle)
{
    if (d < 0) return INCONNU;
    int proche = d < seuil_cm;
    if (proche && obstacle) return OCCUPEE;
    if (!proche && !obstacle) return LIBRE;
    return INCOHERENT;
}

/* validation puis application d'une commande recue par MQTT */
static void traiter(commande_t *c, int confirme)
{
    cJSON *j = cJSON_Parse(c->data);
    if (j == NULL) {
        alerte("commande_invalide", "REFUSEE", "JSON invalide");
        state_a_publier = 1;
        return;
    }

    if (c->sujet == 'c') {
        cJSON *m = cJSON_GetObjectItem(j, "mode");
        cJSON *b = cJSON_GetObjectItem(j, "barriere");

        if (m == NULL && b == NULL)
            alerte("commande_invalide", "REFUSEE", "champ mode ou barriere attendu");

        if (cJSON_IsString(m) && m->valuestring != NULL) {
            if (strcmp(m->valuestring, "AUTO") == 0) mode_manuel = 0;
            else if (strcmp(m->valuestring, "MANUEL") == 0) mode_manuel = 1;
            else alerte("commande_invalide", "REFUSEE", "mode inconnu");
        }

        if (cJSON_IsString(b) && b->valuestring != NULL) {
            if (!mode_manuel) {
                alerte("barriere_refusee", "REFUSEE", "mode AUTO : barriere automatique");
            } else if (strcmp(b->valuestring, "FERMER") == 0) {
                barriere = 0;
            } else if (strcmp(b->valuestring, "OUVRIR") == 0) {
                if (confirme == LIBRE) barriere = 1;
                else alerte("ouverture_refusee", "REFUSEE",
                            confirme == OCCUPEE ? "place occupee" :
                            confirme == INCONNU ? "etat inconnu" : "detection incoherente");
            } else {
                alerte("commande_invalide", "REFUSEE", "barriere inconnue");
            }
        }
    } else {
        cJSON *s = cJSON_GetObjectItem(j, "seuil_cm");
        cJSON *n = cJSON_GetObjectItem(j, "confirm_n");
        cJSON *p = cJSON_GetObjectItem(j, "periode_ms");

        if (s == NULL && n == NULL && p == NULL)
            alerte("config_invalide", "REFUSEE", "aucun parametre reconnu");

        if (cJSON_IsNumber(s)) {
            if (s->valuedouble >= 5 && s->valuedouble <= 200) seuil_cm = (float)s->valuedouble;
            else alerte("config_invalide", "REFUSEE", "seuil_cm hors plage 5-200");
        }
        if (cJSON_IsNumber(n)) {
            if (n->valueint >= 1 && n->valueint <= 20) confirm_n = n->valueint;
            else alerte("config_invalide", "REFUSEE", "confirm_n hors plage 1-20");
        }
        if (cJSON_IsNumber(p)) {
            if (p->valueint >= 200 && p->valueint <= 10000) periode_ms = p->valueint;
            else alerte("config_invalide", "REFUSEE", "periode_ms hors plage 200-10000");
        }
    }

    cJSON_Delete(j);
    state_a_publier = 1;
}

void app_main(void)
{
    gpio_set_direction(TRIG, GPIO_MODE_OUTPUT);
    gpio_set_direction(ECHO, GPIO_MODE_INPUT);
    gpio_set_direction(IR, GPIO_MODE_INPUT);
    gpio_set_direction(LED_VERTE, GPIO_MODE_OUTPUT);
    gpio_set_direction(LED_ROUGE, GPIO_MODE_OUTPUT);

    file_cmd = xQueueCreate(8, sizeof(commande_t));
    wifi_init();

    int confirme = INCONNU, candidat = INCONNU, compte = 0;
    int precedent = INCONNU, inconnu_signale = 0;
    int barriere_pub = 0;
    int seq = 0;
    int64_t dernier_tel = 0;

    while (1) {
        commande_t c;
        while (xQueueReceive(file_cmd, &c, 0) == pdTRUE) traiter(&c, confirme);

        float d = mesurer();
        int obstacle = (gpio_get_level(IR) == 0);
        int brut = decider(d, obstacle);

        if (brut == candidat) compte++;
        else { candidat = brut; compte = 1; }
        if (compte >= confirm_n) confirme = candidat;

        if (confirme != precedent) {
            if (confirme == INCOHERENT)
                alerte("incoherence", "ACTIVE", "ultrason et IR en desaccord");
            if (precedent == INCOHERENT)
                alerte("incoherence", "RESOLUE", "capteurs d'accord");
            if (confirme == INCONNU) {
                alerte("mesure_invalide", "ACTIVE", "distance non mesuree");
                inconnu_signale = 1;
            }
            if (precedent == INCONNU && inconnu_signale) {
                alerte("mesure_invalide", "RESOLUE", "mesure valide");
                inconnu_signale = 0;
            }
            precedent = confirme;
            state_a_publier = 1;
        }

        if (!mode_manuel) barriere = (confirme == LIBRE);
        if (barriere != barriere_pub) {
            barriere_pub = barriere;
            state_a_publier = 1;
        }

        gpio_set_level(LED_VERTE, barriere);
        gpio_set_level(LED_ROUGE, confirme == OCCUPEE || confirme == INCOHERENT);

        printf("dist=%.1f cm | IR=%d | brut=%s | etat=%s | mode=%s | barriere=%s\n",
               d, obstacle, noms[brut], noms[confirme],
               mode_manuel ? "MANUEL" : "AUTO", barriere ? "OUVERTE" : "FERMEE");

        int64_t maintenant = esp_timer_get_time() / 1000;
        if (mqtt_ok && maintenant - dernier_tel >= periode_ms) {
            char msg[200];
            snprintf(msg, sizeof(msg),
                "{\"seq\":%d,\"distance\":{\"value\":%.1f,\"unit\":\"cm\",\"valid\":%s},\"ir\":%d,\"etat\":\"%s\"}",
                ++seq, d, d >= 0 ? "true" : "false", obstacle, noms[confirme]);
            publier(PREFIX "/telemetry", msg, 0, 0);
            dernier_tel = maintenant;
        }
        if (mqtt_ok && state_a_publier) {
            publier_state(confirme);
            state_a_publier = 0;
        }

        vTaskDelay(pdMS_TO_TICKS(200));
    }
}