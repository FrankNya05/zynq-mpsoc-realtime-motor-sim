# Interfaces entre modules

Document de référence pour tous les échanges entre unités de calcul. Toute modification fait l'objet d'une
*pull request* relue par les modules concernés.

> **Statut : proposition du module communication (r5-comm), à valider en réunion.**
> Les valeurs marquées « à confirmer » dépendent d'un choix d'un autre module ou du *block design* Vivado.

## Synchronisation

| Élément | Valeur retenue | Justification |
|---|---|---|
| Base de temps commune | Impulsion `top_10us` du FPGA (`fpga/src/base_temps.vhd`), reliée à une interruption PL → PS (`pl_ps_irq0`) | Le FPGA cadence déjà le modèle électrique : tous les modules démarrent leur pas sur le même signal, sans dérive entre horloges |
| Pas du modèle électrique (FPGA) | 200 ns | Imposé par l'énoncé ; calcul mesuré : 130 ns |
| Pas du modèle mécanique (A53) | 10 µs, déclenché par l'interruption `top_10us` | Un pas mécanique par pas de synchronisation |
| Période de la boucle de courant (R5 cœur 0) | 10 µs, déclenchée par `top_10us` (à confirmer par r5-controle) | |
| Période de la boucle de vitesse (R5 cœur 0) | Multiple entier de 10 µs (à confirmer par r5-controle) | |
| Période MLI | 50 µs (20 kHz) | Le rapport cyclique n'est appliqué qu'au `top_mli` |
| Acquisition pour le PC (R5 cœur 1) | Tâche FreeRTOS périodique de 1 ms, sans interruption 10 µs | Lire 1 pas sur 100 réalise directement la décimation ; 100 000 interruptions/s sur le cœur FreeRTOS seraient inutiles |

Déroulement d'un pas de 10 µs :

1. Le FPGA émet `top_10us` et fige les valeurs de sortie dans ses registres (`IA`, `IL`, `NUM_PAS`).
2. L'A53 et le R5 cœur 0 reçoivent l'interruption et lisent `IA` dans les registres du FPGA ; le R5 cœur 0 lit aussi `IL`.
3. L'A53 calcule ω_m et ω_L, écrit `E` (f.c.é.m.) dans le FPGA et les vitesses en mémoire partagée.
4. Le R5 cœur 0 calcule `d` et l'écrit dans `RAPPORT` ; le FPGA l'applique au prochain `top_mli`.
5. Le R5 cœur 1 lit la mémoire partagée toutes les 1 ms et range l'échantillon dans son tampon circulaire.

## Signaux échangés

| Signal | Producteur → consommateur(s) | Unité | Format | Support | Période |
|---|---|---|---|---|---|
| Courant d'induit `i_a` | FPGA → R5, A53 | A | Registre FPGA : 48 bits signé, 32 après la virgule ; converti en `float` par le processeur lecteur | Registres AXI-Lite du FPGA | 10 µs (valeur figée au `top_10us`) |
| Courant de l'inductance du buck `i_Lb` | FPGA → R5 cœur 0 | A | Registre FPGA : 48 bits signé, 32 après la virgule, **de signe inversé** (le FPGA fournit `x_il_neg` = −i_Lb) ; le lecteur convertit en `float` puis change le signe | Registres AXI-Lite du FPGA | 10 µs (valeur figée au `top_10us`) |
| f.c.é.m. `e` | A53 → FPGA | V | 48 bits signé, 32 après la virgule | Registres AXI-Lite du FPGA | 10 µs |
| Vitesse du rotor `ω_m` | A53 → R5 | rad/s | `float` (32 bits) | Mémoire partagée | 10 µs |
| Vitesse de la charge `ω_L` | A53 → R5 | rad/s | `float` (32 bits) | Mémoire partagée | 10 µs |
| Rapport cyclique `d` | R5 → FPGA | — (0 à 250, 125 = 50 %) | Entier non signé 8 bits | Registre AXI-Lite du FPGA | 50 µs |
| Consigne de vitesse `ω_L*` | PC → R5 cœur 1 → R5 cœur 0 | rad/s | `float` (32 bits) | UDP, puis mémoire partagée | à la demande |
| Couple résistif `T_L` | PC → R5 cœur 1 → A53 | N·m (5 par défaut) | `float` (32 bits) | UDP, puis mémoire partagée | à la demande |

Le FPGA reçoit la f.c.é.m. `e` et non ω_m : `e = k·ω_m` est calculée par l'A53 (constante `k` du modèle Simulink, à confirmer par a53).

## Registres AXI-Lite du FPGA (à confirmer par fpga)

Adresse de base : attribuée par le *block design* (à confirmer). Tous les registres font 32 bits.

| Décalage | Nom | Accès | Contenu |
|---|---|---|---|
| 0x00 | `IA_BAS` | lecture | bits 31..0 de `x_ia`, figés au `top_10us` |
| 0x04 | `IA_HAUT` | lecture | bits 47..32 de `x_ia`, étendus en signe sur 32 bits |
| 0x08 | `E_BAS` | écriture | bits 31..0 de `e` |
| 0x0C | `E_HAUT` | écriture | bits 47..32 de `e` ; l'écriture de ce mot valide la nouvelle valeur |
| 0x10 | `RAPPORT` | écriture | bits 7..0 : rapport cyclique, 0 à 250 |
| 0x14 | `NUM_PAS` | lecture | compteur de pas de 10 µs, incrémenté à chaque `top_10us` |
| 0x18 | `IL_BAS` | lecture | bits 31..0 de `x_il_neg` (= −i_Lb), figés au `top_10us` |
| 0x1C | `IL_HAUT` | lecture | bits 47..32 de `x_il_neg`, étendus en signe sur 32 bits |

Figer `IA` et `IL` au `top_10us` garantit que l'A53 et le R5 cœur 0 lisent la même valeur pendant tout le pas.

`IL` suit exactement le modèle de `IA` (même format, même instant de capture). Le FPGA fournit −i_Lb, l'état 0 de son modèle d'état ; le R5 cœur 0 retrouve le courant de l'inductance ainsi : `i_Lb_A = -(float)(int64_t)(((uint64_t)IL_HAUT << 32) | IL_BAS) / 4294967296.0f`.

## Carte mémoire partagée

| Zone | Adresse de base | Taille | Utilisation | Attribut de cache |
|---|---|---|---|---|
| Échanges entre processeurs | `0x0700_0000` (DDR, comme l'exemple de l'enseignant) | 64 Ko | Structure `memoire_partagee_t` ci-dessous | Non cacheable sur A53 et R5 |

Cette zone doit être exclue des régions mémoire de chaque application (`lscript.ld`) pour qu'aucun programme n'y place ses variables.

Structure `memoire_partagee_t` (décalages en octets, valeurs sur 32 bits, *little-endian*) :

| Décalage | Champ | Type | Écrit par | Lu par |
|---|---|---|---|---|
| 0x00 | `num_pas` | `uint32_t` | A53 (recopie de `NUM_PAS` en fin de pas) | R5 cœur 1 |
| 0x04 | `i_a_A` | `float` | A53 (conversion de `IA`) | R5 cœur 1 |
| 0x08 | `omega_m_rad_s` | `float` | A53 | R5 cœur 0, R5 cœur 1 |
| 0x0C | `omega_L_rad_s` | `float` | A53 | R5 cœur 0, R5 cœur 1 |
| 0x10 | `rapport` | `uint32_t` | R5 cœur 0 | R5 cœur 1 |
| 0x14 | `consigne_omega_L_rad_s` | `float` | R5 cœur 1 | R5 cœur 0 |
| 0x18 | `couple_resistif_N_m` | `float` | R5 cœur 1 | A53 |
| 0x1C | `compteur_consignes` | `uint32_t` | R5 cœur 1 (incrémenté à chaque nouvelle consigne) | R5 cœur 0, A53 |

Règle : **un seul écrivain par champ**, ce qui évite qu'un cœur écrase la valeur d'un autre.
Le lecteur compare `num_pas` avant et après sa lecture : s'il a changé, il relit (échantillon cohérent).

## Communication PC ↔ carte

| Élément | Valeur |
|---|---|
| Adresse IP de la carte / masque | 192.168.1.10 / 255.255.255.0 (exemple de l'enseignant) |
| Adresse IP du PC | 192.168.1.1 / 255.255.255.0 |
| Protocole et port | UDP ; port 5005 : données carte → PC ; port 5006 : consignes PC → carte |
| Format des trames | Données : 16 octets *little-endian* = `num_pas` (`uint32`), `i_a` (`float`, A), `ω_m` (`float`, rad/s), `ω_L` (`float`, rad/s). Consignes : 8 octets = `ω_L*` (`float`, rad/s), `T_L` (`float`, N·m) |
| Facteur de décimation | 100 : un échantillon toutes les 1 ms, soit 1 000 points/s |

UDP plutôt que TCP : sans connexion ni retransmission, il n'introduit pas de retard ; la perte d'un point d'affichage est sans conséquence.
En Python : `struct.unpack('<Ifff', trame)` pour les données et `struct.pack('<ff', omega_L, T_L)` pour les consignes.
