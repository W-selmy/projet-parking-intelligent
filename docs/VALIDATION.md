# Résultats de validation

Validation locale effectuée le 20 décembre 2026.

| Vérification | Résultat |
|---|---|
| Firmware ESP32, ESP-IDF 5.5.5, `idf.py build` | Réussite ; fichiers ELF, BIN et flasher_args.json générés |
| Taille application | 0xda0d0 octets ; 15 % disponibles dans la partition application |
| Installation npm avec dépendances verrouillées | Vérifiée localement |
| Tests `npm --prefix node-red test` | 3 tests réussis |
| Démarrage Node-RED 5.0.9 + FlowFuse Dashboard 1.38.0 | Réussite sur 127.0.0.1:1881 |
| Page `/dashboard/parking` | HTTP 200, rendu vérifié dans le navigateur |
| Scénario libre | Bandeau vert, symbole P, IR sans obstacle |
| Scénario occupé | Bandeau rouge, voiture, IR avec obstacle, distance proche |
| Scénario incohérent | Bandeau orange, désaccord des capteurs |
| Scénario inconnu | État inconnu, texte « Mesure invalide » |
| Pause de télémétrie | Avertissement « Données anciennes (> 5 s) » observé |

Les tests vérifient les identifiants et les liens des flows, l'absence de nœuds MQTT dans la démo, la compatibilité des scénarios avec le traitement original et l'application du seuil aux textes du dashboard.

Les captures sont des captures réelles du dashboard alimenté par des messages synthétiques : [libre](images/simulation-libre.png), [occupée](images/simulation-occupee.png), [incohérente](images/simulation-incoherente.png).

Le build du firmware réussit, mais le firmware n'a pas été flashé sur une carte ni exécuté dans Wokwi pendant cette validation. La chaîne réseau réelle Wi-Fi → MQTT → dashboard et les commandes de barrière n'ont pas été validées de bout en bout. Les tests automatiques concernent les flows JavaScript, pas l'exécution du code C sur ESP32.
