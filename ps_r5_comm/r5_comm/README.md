# r5_comm — application du R5 cœur 1 (FreeRTOS + lwIP)

Application Vitis du **second R5** (mode séparé) : elle relie la mémoire partagée de la carte au PC.
Contrat respecté : [`docs/interfaces.md`](../../docs/interfaces.md) (mémoire partagée à `0x0700_0000`,
trames `'<Ifff'` / `'<ff'`, ports 5005 / 5006, décimation 100).

```
A53 (10 µs) ──► mémoire partagée ──► [ACQUISITION 1 ms, prio 5] ──► tampon circulaire (1024)
                                                                         │
PC ◄── série (pont_serie_udp.py) ou UDP ◄── [ENVOI, prio 2] ◄────────────┘
PC ──► [RÉCEPTION, prio 3] ──► consigne ω_L*, T_L puis compteur_consignes + 1 ──► R5 cœur 0, A53
```

Aucune interruption du FPGA sur ce cœur : lire 1 pas sur 100 toutes les 1 ms réalise la décimation.

## Fichiers (`src/`)

| Fichier | Rôle |
|---|---|
| `config_r5_comm.h` | réglages : `LIAISON_UDP` (0 = série, 1 = UDP), période, tampon, bornes, priorités |
| `memoire_partagee.h/.c` | structure `memoire_partagee_t` (décalages vérifiés par `_Static_assert`), région MPU non cacheable, lecture cohérente (`num_pas` avant/après), écriture des consignes (valeurs, `dmb`, puis compteur) |
| `tampon_circulaire.h/.c` | un producteur / un consommateur, sans verrou ; tampon plein = nouvel échantillon perdu et compté |
| `liaison_pc.h` | interface commune aux deux supports |
| `liaison_serie.c` | UART0 à 921 600 bauds, trames de `../src/comm_serie.c` (compatibles avec `../pc/pont_serie_udp.py`) |
| `liaison_udp.c` | GEM2, UDP 192.168.1.10 → 192.168.1.1:5005, consignes sur le port 5006 |
| `main.c` | tâches d'acquisition, d'envoi (+ bilan toutes les 10 s) et de réception |
| `lscript.ld` | programme en DDR `0x0C00_0000`–`0x0FFF_FFFF` (zone R5 cœur 1 de `docs/interfaces.md`), vecteurs en ATCM |

## Reconstruire dans Vitis 2022.2

1. Plateforme `carte_axi_buck` (`vivado/carte_axi_buck.xsa`) : ajouter un domaine **freertos10_xilinx** sur
   `psu_cortexr5_1`, bibliothèque **lwip211** en `SOCKET_API`, `lwip_dhcp` = false, `tick_rate` = 1000.
2. *Application Project* `r5_comm` sur ce domaine, modèle « FreeRTOS lwIP Echo Server », puis remplacer
   `src/` par ce dossier (supprimer `main.c` et `echo.c` du modèle).
3. Lancer avec une seule configuration qui charge `a53_meca` (A53) et `r5_comm` (R5 #1).
4. PC : `python ../pc/pont_serie_udp.py --port COMx`, puis `python ../sim/recepteur_test.py`.

## Résultats sur la carte (19 décembre 2026, liaison série, FPGA + A53 + R5 cœur 1)

A53 : `a53_meca` avec RAPPORT fixe = 75/250 (le R5 cœur 0 ne tournait pas).

| Mesure | Résultat |
|---|---|
| Réveils de l'acquisition | 1 000 / s, période 997–1 000 µs (gigue ≤ 3 µs) |
| Durée d'une acquisition | moyenne 1,72 µs, max 7,24 µs (WCET observé) |
| Échantillons / figés / incohérents | 160 001 / 0 / 0 en 160 s ; 8,7 % relus au 2e essai |
| Écart de `num_pas` | 99 à 101 (0,55 % ≠ 100) ; 1 000 010 pas en 10 s |
| Tampon | 6 / 1024 au maximum, 0 perte |
| Reçu par le PC (`recepteur_test.py`) | ≈ 1 000 trames/s, 0 perdue, 0 mal formée |
| Valeurs (T_L = 5 N·m) | i_a = 16,67 A, ω_m = ω_L = 99,44 rad/s |
| Consigne PC `--consigne 100 --couple 3` | acceptée ; i_a → 10,00 A (= 16,667 × 3/5), ω_m → 99,66 rad/s |

Correction après la première mesure : la trame série n'est écrite que si la FIFO de l'UART a la place
(seuil `TTRIG` = 45) ; avant, l'envoi qui suivait le bilan texte bloquait l'ordonnanceur ~205 µs.

## Reste à faire

- Ethernet : la puce KSZ9131 de la ZUBoard demande un correctif du BSP (délais RGMII) avant `LIAISON_UDP 1`.
- Essai avec le R5 cœur 0 (contrôle) : la consigne de vitesse n'est utilisée que par lui.
- Lecture cohérente : la vérification `num_pas` avant/après laisse une fenêtre d'environ 100 ns
  sur 10 µs (au pire, i_a et ω de deux pas voisins) ; sans effet sur un affichage à 1 ms.
