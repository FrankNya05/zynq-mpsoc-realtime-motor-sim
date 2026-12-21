# Démarrer le système complet

Le système tourne sur les quatre unités de la ZUBoard : FPGA (buck + induit, MLI), A53 (mécanique),
R5 cœur 0 (commande) et R5 cœur 1 (communication avec le PC). L'interface Python (`gui_python/`)
affiche les courants et vitesses et envoie la consigne de vitesse et le couple résistif.

Deux liaisons possibles entre la carte et le PC : **Ethernet** (liaison demandée par l'énoncé) ou
**série** par le câble USB (plan B, via un pont sur le PC). Le choix se fait à la compilation.

## Réglages selon la liaison

| Fichier | Ethernet | Série |
|---|---|---|
| `ps_r5_comm/r5_comm/src/config_r5_comm.h` | `LIAISON_UDP 1` | `LIAISON_UDP 0` |
| `ps_r5_controle/r5/integration/main_integration.c` | `AFFICHAGE_UART 1` (bilan du R5 cœur 0 toutes les 10 s) | `AFFICHAGE_UART 0` (obligatoire) |
| `ps_r5_controle/r5/integration/main_integration.c` | `CONSIGNE_MEMOIRE 1` | `CONSIGNE_MEMOIRE 1` |

Après un changement : rebuild de l'application concernée (`r5_comm` ou `app_r5_integration`).

Dans les deux cas, le R5 cœur 0 et l'A53 attendent le démarrage : le moteur reste à l'arrêt tant
qu'aucune consigne n'a été envoyée depuis l'interface (i_a ≈ 16,7 A pour tenir T_L = 5 N·m à ω = 0).

## Démarrage en Ethernet

1. Câble Ethernet entre la ZUBoard et le port RJ45 du PC ; câble micro-USB branché ; carte alimentée.
2. Adresse du PC (une seule fois) : `ncpa.cpl` → clic droit sur la carte **Ethernet** (Realtek) →
   Propriétés → Protocole Internet version 4 → adresse `192.168.1.1`, masque `255.255.255.0`,
   passerelle et DNS vides.
3. Tera Term sur le port série de la carte (**USB Serial Port**, voir le Gestionnaire de périphériques →
   Ports), **115 200 bauds**. On y verra les bilans du R5 cœur 0 et du R5 cœur 1.
4. Vitis : clic droit sur `app_r5_integration_system` → **Run As → Launch Hardware**
   (reprogramme le FPGA et lance l'A53, le R5 cœur 0 et le R5 cœur 1).
5. Tera Term doit afficher `A53 actif : demarrage de la commande` (R5 cœur 0) et l'initialisation
   de la liaison UDP (R5 cœur 1).
6. PowerShell : `ping 192.168.1.10` → réponses en moins de 1 ms.
7. Depuis la racine du dépôt : `python gui_python/main.py` (adresse de la carte par défaut :
   192.168.1.10). En haut de la fenêtre : `Carte : 192.168.1.10`, « Réception OK », environ 1 000 trames/s.
8. Entrer une consigne et un couple, puis **Envoyer**.

## Démarrage en série

1. Réglages de la colonne « Série » ci-dessus, puis rebuild de `r5_comm` et de `app_r5_integration`.
2. Vitis : **Run As → Launch Hardware** sur `app_r5_integration_system`.
3. **Fermer Tera Term** : le pont doit ouvrir le port COM seul. Le R5 cœur 1 passe l'UART à 921 600 bauds.
4. Terminal 1, racine du dépôt : `python ps_r5_comm/pc/pont_serie_udp.py --port COMx`
   (port **USB Serial Port** de la carte ; `pip install pyserial` la première fois).
   Le pont affiche environ 1 000 trames/s, 0 rejetée, 0 saut de num_pas.
5. Terminal 2 : `python gui_python/main.py --carte 127.0.0.1`.
6. Entrer une consigne et un couple, puis **Envoyer**.

Le pont traduit entre le port série et l'UDP : l'interface est la même dans les deux modes,
elle croit parler à une carte à l'adresse 127.0.0.1 (le PC lui-même).

## En cas de problème

| Symptôme | Cause probable |
|---|---|
| 0 trame/s, le pont affiche « 0 trames/s » | `r5_comm` compilé en Ethernet (`LIAISON_UDP 1`) alors qu'on utilise le pont |
| L'interface reste « En attente de données » en Ethernet | mauvaise adresse du PC, câble, ou interface lancée avec `--carte 127.0.0.1` |
| `ping 192.168.1.10` sans réponse | adresse du PC ; partage de connexion Windows actif sur le Wi-Fi (il impose 192.168.137.1 à l'Ethernet : Wi-Fi → Propriétés → Partage → décocher) |
| Carte Ethernet absente de `ncpa.cpl` | pilote en erreur (Gestionnaire de périphériques, triangle jaune, code 43) : désinstaller le périphérique sans supprimer le pilote, puis « Rechercher les modifications sur le matériel » |
| Le pont ne peut pas ouvrir le port COM | Tera Term (ou un autre terminal) l'occupe encore |
| Trames rejetées en série | le R5 cœur 0 écrit sur l'UART : `AFFICHAGE_UART` doit valoir 0 |
| Le moteur reste à l'arrêt | aucune consigne envoyée depuis l'interface |
