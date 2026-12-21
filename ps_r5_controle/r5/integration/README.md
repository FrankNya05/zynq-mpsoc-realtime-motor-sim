# Application R5 cœur 0 pour le système intégré

Version de l'application qui tourne avec le vrai FPGA et la vraie mécanique de l'équipe. Elle est séparée de
`../main.c` (tests unitaires sur la carte), qui reste intacte : en cas de problème d'intégration, les essais
unitaires restent disponibles.

| Fichier | Rôle |
|---|---|
| `main_integration.c` | Interruption `top_mli` (n° 122, front montant), un calcul par interruption, contrôle que NUM_PAS avance de 5, journal envoyé par l'UART |
| `es_systeme.c/.h` | Lecture des registres FPGA (IA, IL, NUM_PAS), écriture de RAPPORT, mémoire partagée non cacheable |
| `analyse_integration.py` | Courbes ω_L, i_a, i_Lb, d de la carte, superposées à Simulink si le journal est donné |

Réglages en tête de `main_integration.c` :
- `AVEC_A53` : 0 = essai R5 + FPGA seuls (vitesses forcées à 0 : rotor bloqué) ; 1 = système complet.
- `CONSIGNE_MEMOIRE` : 0 = scénario programmé (0 → 100 rad/s à 0,05 s, comme Simulink) ; 1 = consigne envoyée par
  le PC, transmise par le R5 cœur 1.
- `AFFICHAGE_UART` : 0 = aucun affichage ; 1 = bilan toutes les 10 s (pas manqués, durée du calcul, période de
  commande), pour montrer en direct que la commande tient son pas ; 2 = journal des 2,5 premières secondes
  (essais 1 à 4).

## Liaison avec le PC : série ou Ethernet

L'UART0 est partagée : en liaison série, le R5 cœur 1 y envoie ses trames, et le R5 cœur 0 doit rester muet.

| Réglage | Liaison série | Ethernet (UDP) |
|---|---|---|
| `ps_r5_comm/r5_comm/src/config_r5_comm.h` | `LIAISON_UDP 0` | `LIAISON_UDP 1` |
| `main_integration.c` (ce dossier) | `AFFICHAGE_UART 0` | `AFFICHAGE_UART 1` (bilan) ou `0` |
| PC | `python ps_r5_comm/pc/pont_serie_udp.py --port COMx`, puis `python gui_python/main.py --carte 127.0.0.1` | `python gui_python/main.py` |

Projet Vitis : nouvelle application sur le domaine R5 cœur 0 de la plateforme créée à partir du XSA final, avec
des liens vers `../../src/` (contrôleur) et vers les fichiers de ce dossier. Zone de DDR propre au R5 cœur 0 dans
`lscript.ld`, sans chevaucher la mémoire partagée (0x0700_0000) ni les autres cœurs.

## Essais réalisés (`essais/`)

| N° | Essai | Résultat |
|---|---|---|
| 1 | R5 + FPGA, sans A53 (rotor bloqué) | 0 pas manqué ; i_a tenu à 50,00 A sans oscillation |
| 2 | FPGA + A53 + R5, ancien modèle mécanique (frottement vers le bâti) | échanges validés ; oscillation rotor/charge (arbre non amorti) |
| 3 | FPGA + A53 + R5, nouveau modèle, démarrage non synchronisé | ω_L atteint 100 rad/s ; ω_L ≈ −4,4 rad/s au démarrage de la commande |
| 4 | FPGA + A53 + R5, démarrage synchronisé (A53 attend RAPPORT ≠ 0) | validation contre Simulink : même régime, montée ≈ 9 % plus rapide (i_a 51-54 A contre 50,5 A, cause à identifier) |
