# Parking intelligent — ESP32, MQTT et Node-RED

Un prototype IoT de supervision d'une place de parking : un **ESP32** croise les mesures d'un capteur ultrason et d'un capteur infrarouge, confirme l'état de la place, pilote une barrière représentée par une LED et publie les résultats par **MQTT**. Un tableau de bord **FlowFuse Dashboard 2.0 / Node-RED** affiche l'état, la distance et la fraîcheur des données.

Le dépôt comprend le firmware **ESP-IDF**, le circuit **Wokwi**, le flow MQTT d'origine et une **simulation logicielle locale**, utilisable sans ESP32 et sans connexion à un broker.

## Aperçu de la simulation

![Place libre — tableau de bord exécuté avec des données synthétiques](docs/images/simulation-libre.png)

![Place occupée — tableau de bord exécuté avec des données synthétiques](docs/images/simulation-occupee.png)

Ces captures proviennent du dashboard Node-RED réellement exécuté avec le générateur de données du dépôt. Elles ne constituent pas une validation du firmware sur ESP32 ou dans Wokwi.

## Fonctionnalités

- Détection à deux capteurs : distance et présence IR active à l'état bas.
- Quatre états : `LIBRE`, `OCCUPEE`, `INCONNU`, `INCOHERENT`.
- Confirmation sur plusieurs mesures consécutives pour limiter les transitions parasites.
- Modes `AUTO` et `MANUEL`, commandes MQTT et refus d'ouverture si la place n'est pas confirmée libre.
- Paramètres modifiables : seuil de distance, nombre de confirmations et période de télémétrie.
- Statut MQTT retenu, Last Will `offline`, alertes d'incohérence et de mesure invalide.
- Dashboard : état coloré, jauge de distance, historique, état des capteurs et avertissement après cinq secondes sans télémétrie.
- Démo locale avec boutons de scénarios, illustration de la place et voiture en SVG.

## Architecture

```mermaid
flowchart LR
    US[Ultrason : distance] --> ESP[ESP32 / ESP-IDF]
    IR[IR : présence] --> ESP
    ESP --> LED[LED verte : barrière simulée\nLED rouge : occupation ou incohérence]
    ESP <-->|MQTT| MQTT[Broker HiveMQ]
    MQTT --> NR[Node-RED : traitement et fraîcheur]
    NR --> UI[FlowFuse Dashboard 2.0]
    DEMO[Générateur logiciel local] -. alternative sans matériel .-> NR
```

Dans le mode matériel, la décision est prise par le firmware. Le dashboard affiche le champ `etat` reçu : il ne recalcule pas la fusion des capteurs. Dans la démo, des messages synthétiques sont injectés directement dans les mêmes fonctions de présentation, sans passer par MQTT.

## Démarrage rapide — sans matériel

Prérequis : **Node.js >= 22.9**, npm et Git. Les versions des dépendances sont verrouillées dans `node-red/package-lock.json`.

```bash
git clone https://github.com/W-selmy/projet-parking-intelligent.git
cd projet-parking-intelligent
npm --prefix node-red ci
npm --prefix node-red start
```

- Dashboard : **http://127.0.0.1:1881/dashboard/parking**
- Éditeur Node-RED : **http://127.0.0.1:1881/**
- Arrêt : `Ctrl+C` dans le terminal.

Le serveur écoute uniquement sur la machine locale. Le port peut être changé avec la variable d'environnement `PARKING_PORT`. Votre répertoire habituel `~/.node-red` n'est pas utilisé.

### Scénarios de démonstration

| Bouton | Données synthétiques | Affichage attendu |
|---|---|---|
| `LIBRE` | Distance proche de 100 cm, IR = 0 | Place libre, symbole P |
| `OCCUPEE` | Distance proche de 10 cm, IR = 1 | Place occupée, voiture |
| `INCOHERENT` | Distance proche de 100 cm, IR = 1 | Désaccord des capteurs |
| `INCONNU` | Distance invalide, valeur -1 | État inconnu ; pas de nouveau point de distance |
| `PAUSE` | Arrêt de la télémétrie | Données anciennes après 5 s |

La démo produit un message par seconde et fait légèrement varier la distance. Les transitions sont immédiates : **elle simule les messages du firmware, pas son exécution, sa confirmation temporelle ni les commandes de barrière**. Après `PAUSE`, cliquer sur un autre scénario pour reprendre. Une mesure invalide ne remet pas la jauge à zéro : celle-ci conserve la dernière distance valide.

Pour régénérer le flow de démo après modification du flow d'origine :

```bash
npm --prefix node-red run generate
npm --prefix node-red test
```

## Matériel et câblage

| Élément | Signal | GPIO ESP32 |
|---|---|---|
| Ultrason, HY-SRF05 visé / HC-SR04 dans Wokwi | TRIG | 5 |
| Ultrason | ECHO | 18 |
| IR, FC-51 visé / interrupteur dans Wokwi | Détection active à 0 | 19 |
| LED verte, avec résistance 330 Ω | Barrière ouverte | 25 |
| LED rouge, avec résistance 330 Ω | Occupation ou incohérence | 26 |

Le circuit de simulation utilise un ESP32 DevKit C V4, un HC-SR04 et un interrupteur à glissière pour remplacer le capteur IR. Relier les masses ensemble. Sur matériel réel, adapter le niveau ECHO d'un module à sortie 5 V à l'entrée 3,3 V de l'ESP32 et vérifier également le niveau de sortie du module IR. La LED verte représente une barrière : aucun servomoteur n'est implémenté.

## Logique de détection

Le seuil initial est **20 cm**. Une distance exactement égale au seuil appartient au cas « loin ».

| Distance | IR : obstacle | État brut |
|---|---|---|
| Invalide / délai dépassé | Indifférent | `INCONNU` |
| `< seuil_cm` | 1 | `OCCUPEE` |
| `>= seuil_cm` | 0 | `LIBRE` |
| Toute autre combinaison valide | Désaccord | `INCOHERENT` |

Le firmware mesure environ toutes les **200 ms**, en plus du temps de mesure. Par défaut, **3 résultats identiques consécutifs** sont nécessaires pour confirmer un état. La télémétrie est envoyée toutes les **1 000 ms** par défaut ; `periode_ms` ne modifie pas la cadence de mesure.

En mode `AUTO`, la barrière est ouverte uniquement pour l'état confirmé `LIBRE`. En mode `MANUEL`, la commande `OUVRIR` vérifie cet état lors de sa réception. Le mode manuel ne referme pas automatiquement une barrière déjà ouverte lorsque l'état change.

## Firmware ESP-IDF et Wokwi

Le projet fourni a été configuré pour **ESP-IDF 5.5.5**, cible **ESP32**. Depuis un terminal ESP-IDF configuré :

```bash
cd parking_acq
idf.py set-target esp32
idf.py build
# Pour une carte physique, adapter le port :
idf.py -p COM3 flash monitor
```

Le Wi-Fi est actuellement fixé dans `main.c` à `Wokwi-GUEST`, mot de passe vide, canal 6. Pour une carte physique, adapter ces paramètres localement et ne pas publier vos identifiants personnels. Les paramètres MQTT modifiés à distance sont en mémoire et reviennent aux valeurs initiales au redémarrage.

Pour Wokwi dans VS Code : installer l'extension Wokwi, disposer de l'accès requis par l'extension, ouvrir `parking_acq`, compiler puis lancer **Wokwi: Start Simulator**. `wokwi.toml` référence `build/flasher_args.json` et `build/parking_acq.elf`, générés par ESP-IDF. Régler la distance sur le capteur ultrason et utiliser l'interrupteur : GPIO19 à GND signifie obstacle, GPIO19 à 3,3 V signifie absence d'obstacle. La connexion MQTT du firmware nécessite un accès réseau depuis le simulateur.

Les anciens répertoires de compilation sont exclus du dépôt. Chaque utilisateur doit reconstruire le firmware dans son propre environnement.

## Dashboard connecté au matériel

Arrêter la démo, puis :

```bash
npm --prefix node-red run hardware
```

Ce mode charge `parking_dashboard_flow_v2.json` et se connecte à `broker.hivemq.com:1883`. Il ne contient pas les boutons de simulation. Le flow peut aussi être importé dans une installation Node-RED existante après installation de **`@flowfuse/node-red-dashboard`**, et non de l'ancien package `node-red-dashboard`.

## Protocole MQTT

Préfixe actuel : **`iot/groupe2/parking/wael`**. Les suffixes ci-dessous s'ajoutent à ce préfixe.

| Topic | Sens depuis l'ESP32 | QoS | Retenu | Contenu |
|---|---|---|---|---|
| `/telemetry` | Publication | 0 | Non | Distance, validité, IR, état confirmé, séquence |
| `/state` | Publication | 1 | Oui | État, mode, barrière et paramètres |
| `/status` | Publication | 1 | Oui | `online`, Last Will `offline` |
| `/alerts` | Publication | 1 | Non | Type, état et cause de l'alerte |
| `/cmd` | Abonnement | 1 | — | Commandes de mode et de barrière |
| `/config/set` | Abonnement | 1 | — | Paramètres de détection et publication |

Exemple `/telemetry` :

```json
{"seq":42,"distance":{"value":10.2,"unit":"cm","valid":true},"ir":1,"etat":"OCCUPEE"}
```

Exemple `/state` :

```json
{"etat":"LIBRE","mode":"AUTO","barriere":"OUVERTE","seuil_cm":20.0,"confirm_n":3,"periode_ms":1000}
```

Exemples de commandes JSON à publier, sans retain :

```json
{"mode":"MANUEL","barriere":"OUVRIR"}
```
```json
{"barriere":"FERMER"}
```
```json
{"mode":"AUTO"}
```
```json
{"seuil_cm":25,"confirm_n":4,"periode_ms":1500}
```

Plages acceptées : `seuil_cm` de **5 à 200**, `confirm_n` de **1 à 20**, `periode_ms` de **200 à 10 000**. Des paramètres d'un même message peuvent être appliqués partiellement ; une valeur hors plage déclenche une alerte. Les champs avec un type JSON incorrect ne sont pas systématiquement signalés.

Le broker public est utilisé sans authentification et sans TLS : cette configuration convient à une démonstration. Pour plusieurs instances, choisir un préfixe MQTT et un identifiant client uniques, puis adapter le firmware et le flow ensemble. Pour une installation réelle, utiliser un broker avec authentification, TLS et droits par topic. Le dashboard matériel fourni n'affiche pas `/alerts`, ne propose pas de boutons de commandes et ne sauvegarde pas l'historique en base.

## Organisation du dépôt

```text
parking_acq/
  main/main.c                    Firmware ESP-IDF
  main/CMakeLists.txt            Dépendances du composant
  CMakeLists.txt                 Projet ESP-IDF
  sdkconfig                     Configuration ESP32 fournie
  diagram.json                  Circuit Wokwi
  wokwi.toml                    Chemins des artefacts de simulation
parking_dashboard_flow_v2.json   Flow matériel d'origine
parking_dashboard_demo.json      Flow de démonstration hors ligne
node-red/                       Runtime local et dépendances verrouillées
scripts/                        Génération de la démo et lancement matériel
tests/                          Vérification des flows et messages
docs/                           Analyse technique et captures
```

## Vérification et limites

Voir [l'analyse technique et les résultats de validation](docs/ANALYSE.md). Les captures valident le rendu de la simulation logicielle. La validation sur matériel, le comportement électrique, les délais réseau et l'exécution complète dans Wokwi doivent être vérifiés séparément.

Références : [FlowFuse Dashboard](https://dashboard.flowfuse.com/getting-started/), [Wokwi et ESP-IDF](https://docs.wokwi.com/vscode/esp-idf), [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/get-started/).
