# Analyse technique du projet

## Périmètre

Analyse du firmware `parking_acq/main/main.c`, du circuit Wokwi, de la configuration ESP-IDF et du flow Node-RED fournis. Les fichiers sources d'origine sont conservés. Les ajouts concernent la documentation, le lancement reproductible du dashboard et une simulation de messages indépendante du matériel.

## Fonctionnement observé dans le code

Le firmware mesure le temps de retour ultrason, convertit la durée en centimètres (`durée × 0,0343 / 2`) et lit le GPIO19 comme un signal IR actif bas. L'absence de front montant au bout de 5 ms ou un signal haut de plus de 30 ms invalide la mesure. Une boucle FreeRTOS mesure puis attend 200 ms. La fusion des deux capteurs produit un état brut, confirmé après une série de résultats identiques.

Une file FreeRTOS de huit commandes transmet les messages MQTT au traitement applicatif. À la connexion, le firmware annonce `online`, s'abonne aux commandes et programme la republication de l'état. Un Last Will annonce `offline` en cas de perte de connexion détectée par le broker. Le keepalive est de 15 s ; ce statut n'est donc pas une détection instantanée.

Le dashboard matériel comprend 24 nœuds, dont trois abonnements MQTT. Il mémorise le seuil reçu sur `/state`, affiche les mesures valides et signale l'absence de télémétrie après cinq secondes. L'historique est conservé dans le widget pendant une fenêtre configurée de cinq minutes, sans base de données.

## Limites concrètes à connaître

- La barrière est une LED, sans actionneur physique, capteur de fin de course ni détection anti-écrasement.
- En mode manuel, une barrière déjà ouverte reste ouverte si la place devient occupée : seule la commande d'ouverture est contrôlée.
- Le flow conserve la dernière distance valide lorsqu'une nouvelle mesure est invalide. L'état et le texte du capteur doivent être lus ensemble.
- La limite rouge/verte de la jauge reste fixée à 20 cm, même si `seuil_cm` est modifié par MQTT ; le texte ultrason utilise bien le seuil reçu.
- Le bandeau d'état est mis à jour par `/telemetry`, pas directement par `/state`.
- L'indicateur de fraîcheur est déclenché par l'arrivée d'un message avant validation de son contenu.
- Le seuil de fraîcheur du dashboard (5 s) peut être inférieur à la période de télémétrie autorisée (jusqu'à 10 s).
- La configuration n'est pas persistée en NVS. Les messages de commandes sont tronqués à 199 octets, les fragments MQTT ne sont pas réassemblés et les débordements de file ne sont pas signalés.
- Les erreurs des API ESP-IDF ne sont pas systématiquement contrôlées. Une mesure invalide dès le démarrage ne déclenche pas nécessairement une alerte de transition, puisque l'état initial est déjà `INCONNU`.
- Les champs JSON de type incorrect peuvent être ignorés sans alerte. La mise à jour des paramètres n'est pas transactionnelle.
- Le compteur de confirmation continue de croître tant que l'état brut ne change pas.
- Le broker public, le topic partagé et l'identifiant client fixe peuvent provoquer des collisions entre démonstrations.

Ces points sont documentés ; ils ne sont pas présentés comme corrigés par l'ajout du README ou de la démo.

## Simulation ajoutée

`scripts/generate-demo.js` dérive un flow du dashboard d'origine en retirant les nœuds MQTT. Un générateur émet les mêmes structures de télémétrie et utilise les fonctions originales de présentation. Cinq scénarios sont accessibles depuis le dashboard et l'éditeur. Une illustration SVG représente la place et une voiture ; elle est intégrée au flow et ne dépend d'aucune image distante.

La simulation ne reproduit ni l'exécution ESP32, ni le Wi-Fi, ni MQTT, ni la confirmation des états par le firmware. Elle permet de vérifier le rendu, le routage des messages et la détection de données anciennes.

## Validation

Les résultats effectifs de la session sont consignés dans [VALIDATION.md](VALIDATION.md).
