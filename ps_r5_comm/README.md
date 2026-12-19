# ps_r5_comm — communication entre la carte et le PC

Responsable : Sylla Khady (section 2 de l'énoncé : communication).

Ce module fait sortir les mesures de la carte vers le PC (pour les courbes de l'interface d'Alliya)
et fait entrer les consignes du PC dans la carte (vitesse voulue, couple résistif).
Les formats, adresses et ports sont ceux de [`docs/interfaces.md`](../docs/interfaces.md).

## En une image

```
   CARTE ZUBoard                                   PC
   ─────────────                                   ──────────────────────────────────
   R5  ──► mesures (1 trame par ms) ──câble──►  interface d'Alliya : courbes i_a, ω_m, ω_L
   R5  ◄── consignes (ω_L voulue, couple) ◄───  interface d'Alliya : bouton « Envoyer »
```

Une **trame de mesures** = 16 octets : numéro du pas, courant `i_a`, vitesse moteur `ω_m`, vitesse charge `ω_L`.
Une **trame de consigne** = 8 octets : vitesse voulue `ω_L*`, couple résistif `T_L`.

## Deux chemins possibles, un seul à la fois

| Chemin | Câble | Fichiers | État |
|---|---|---|---|
| **A. Ethernet (UDP)** — chemin prévu | câble réseau + adaptateur USB-Ethernet | `src/comm_pc.c/.h` | écrit, **pas encore utilisable** (voir plus bas) |
| **B. Port série (plan B)** — utilisé aujourd'hui | le câble micro-USB du terminal (COM3) | `src/comm_serie.c/.h` + `pc/pont_serie_udp.py` | **fonctionne sur la carte** |

Les deux chemins envoient **exactement les mêmes trames**. Pour l'interface, rien ne change :
dans le chemin B, le petit programme `pont_serie_udp.py` lit le port série et renvoie les trames en UDP
sur le PC lui-même (adresse 127.0.0.1), comme si elles venaient du réseau.

```
Chemin B :  carte ──câble USB (COM3)──► pont_serie_udp.py ──UDP 5005──► interface d'Alliya
            carte ◄──câble USB (COM3)── pont_serie_udp.py ◄──UDP 5006── interface d'Alliya
```

## Résultat mesuré sur la carte (19 décembre 2026, chemin B)

| Mesure | Résultat |
|---|---|
| Débit | environ 1 000 trames/s (la cadence prévue : 1 trame par ms) |
| Trames reçues pendant le test | plus de 120 000 |
| Trames abîmées (rejetées) | 0 |
| Trames perdues (trous dans le numéro de pas) | 0 |

Test complémentaire sans carte : le code de réception de l'interface (`gui_python/communication.py`)
branché derrière le pont reçoit 4 000 trames sur 4 000, et une consigne de 200 rad/s fait l'aller-retour.

**Pour l'instant, les valeurs envoyées sont fictives** : elles viennent d'un petit modèle (la vitesse rejoint
la consigne en environ 1 s), le même que le simulateur `sim/simulateur_carte.py`. Quand le modèle mécanique (A53)
et l'asservissement (R5 cœur 0) seront sur la carte, on lira leurs vraies valeurs dans la mémoire partagée.

## Faire marcher le chemin B (pas à pas)

### 1. Dans Vitis, une seule fois

1. Copier `src/comm_serie.c` et `src/comm_serie.h` dans le dossier `src` de l'application R5 (`App_r5\src`).
2. Dans `main.c`, sous `#include "transfertDMA.h"`, ajouter :
   ```c
   #include "comm_serie.h"
   ```
3. Dans la fonction `main_thread`, juste après la création de la tâche `fpga_rx`, ajouter :
   ```c
   // Liaison carte <-> PC par le port serie (plan B de l'Ethernet)
   comm_serie_demarrer();
   ```
4. Compiler : clic droit sur `App_r5` → *Build Project*.

### 2. Sur le PC, une seule fois

```bash
pip install pyserial
pip install -r gui_python/requirements.txt
```

### 3. À chaque essai

1. Ouvrir le terminal série de Vitis (COM3, 115200), puis lancer la carte : clic droit sur `App_r5_system` → *Run As* → *Launch Hardware*.
2. Attendre la ligne `R5 SERIE : passage du port a 921600 bauds`. Ensuite le terminal affiche des caractères
   bizarres : c'est normal, la carte parle maintenant 8 fois plus vite.
3. **Fermer le terminal série de Vitis** (bouton X gris) : un seul programme à la fois peut ouvrir COM3.
4. Terminal 1 — lancer le pont :
   ```bash
   python ps_r5_comm/pc/pont_serie_udp.py --port COM3
   ```
   Il affiche toutes les 2 s : `1000 trames/s | ... | rejetees 0 | sauts de num_pas 0`.
   Les messages texte de la carte s'affichent aussi ici, précédés de `[carte]`.
5. Terminal 2 — lancer l'interface :
   ```bash
   python gui_python/main.py --carte 127.0.0.1
   ```
   Résultat attendu : « Réception OK », des courbes qui bougent ; après « Envoyer », `ω_L` rejoint la nouvelle consigne.

## Pourquoi le port série va assez vite

| | 115 200 bauds (vitesse habituelle du terminal) | 921 600 bauds (utilisé ici) |
|---|---|---|
| Octets par seconde disponibles | environ 11 500 | environ 92 000 |
| Besoin : 1 000 trames × 19 octets | 19 000 → **trop** | 19 000 → occupe environ **21 %** |

Une trame série fait 19 octets : 2 octets de début (`AA 55`), les 16 octets de mesures, 1 octet de contrôle.
L'octet de contrôle permet au pont de jeter une trame abîmée au lieu de l'envoyer à l'interface.
Les consignes vont dans l'autre sens avec le début `A5 5A`.
Au démarrage, la carte parle à 115 200 (messages habituels), puis `comm_serie.c` passe le port à 921 600.

## Où en est l'Ethernet (chemin A)

| Vérifié | Résultat |
|---|---|
| Le pilote reconnaît la puce Ethernet de la ZUBoard | **corrigé** : la puce Microchip (KSZ9131, identifiant `0x0022 / 0x1642`) n'était pas connue du pilote Xilinx 2022, d'où une vitesse de 0. Le correctif est dans `correctif_bsp/` |
| Le lien entre la carte et le PC s'établit | oui, à 1 000 puis à 100 Mbit/s (vitesse forcée à 100 par le correctif) |
| Réglages du processeur (broches, horloges du contrôleur GEM2) | conformes au schéma de la ZUBoard, lus pendant que la carte tourne |
| Les paquets passent (ping 192.168.1.10) | **pas encore** : le compteur de paquets reçus du contrôleur Ethernet restait à 0 |
| Adaptateur USB-Ethernet du PC | se déconnectait par moments pendant les essais : à revérifier avant de conclure |

Quand le ping marchera, il suffira d'appeler `comm_pc_demarrer()` à la place de `comm_serie_demarrer()` :
l'interface se lancera alors avec `python gui_python/main.py` (sans `--carte 127.0.0.1`).

### Installer le correctif du pilote Ethernet

Le fichier `correctif_bsp/xemacpsif_physpeed.c` remplace celui du BSP de la plateforme R5 :

```
Platform_R5\psu_cortexr5_0\freertos10_xilinx_domain\bsp\psu_cortexr5_0\libsrc\lwip211_v1_7\src\contrib\ports\xilinx\netif\
```

Ensuite : clic droit sur `Platform_R5` → *Build Project* (attendre que `liblwip4.a` change de date dans
`export\...\bsplib\lib`), puis *Clean* et *Build* de `App_r5`. Au lancement, le terminal doit afficher
`PHY generique : ID1 = 0x0022, ID2 = 0x1642` puis `link speed for phy address 7: 100`.
La ligne `#define GEI1093_FORCER_100M 1` du fichier choisit 100 Mbit/s (mettre 0 pour autoriser 1 000).

## Contenu du dossier

| Dossier / fichier | Rôle |
|---|---|
| `src/comm_serie.c/.h` | Chemin B : envoi des mesures et réception des consignes par le port série |
| `src/comm_pc.c/.h` | Chemin A : la même chose en UDP par Ethernet (lwIP) |
| `pc/pont_serie_udp.py` | Chemin B, côté PC : relie le port série à l'interface (UDP 5005 / 5006) |
| `sim/simulateur_carte.py` | Fausse carte en UDP, pour tester l'interface sans la carte |
| `sim/recepteur_test.py` | Petit récepteur de test, pour vérifier le simulateur ou la carte |
| `correctif_bsp/xemacpsif_physpeed.c` | Correctif du pilote Ethernet pour la puce de la ZUBoard |

## Tester sans la carte

```bash
python ps_r5_comm/sim/simulateur_carte.py                          # terminal 1 : la « carte »
python ps_r5_comm/sim/recepteur_test.py --consigne 150 --couple 3  # terminal 2 : un PC de test
```

Résultat attendu dans le terminal 2 : environ 1 000 trames par seconde, 0 perdue, et ω_L qui rejoint 150 rad/s.

## Avancement

| Étape | État |
|---|---|
| Interfaces (`docs/interfaces.md`) | faites, validées par l'équipe |
| Simulateur de la carte (`sim/`) | fait, testé (1 000 trames/s, 0 perte) |
| Exemple de l'enseignant (DMA FPGA → R5, mémoire partagée) sur la ZUBoard | fait : le R5 reçoit les données du FPGA par DMA |
| Liaison carte ↔ PC par le port série (chemin B) | **fait, testé sur la carte** (1 000 trames/s, 0 perte) |
| Liaison carte ↔ PC par Ethernet (chemin A) | pilote corrigé, lien établi ; les paquets ne passent pas encore |
| Lecture des vraies valeurs dans la mémoire partagée (blocs A53 et R5 cœur 0) | à faire, quand leur code sera sur la carte |
| Liaison `top_10us` → interruption et registres AXI-Lite (avec fpga) | à faire, avec le bitstream d'Ulruch |
