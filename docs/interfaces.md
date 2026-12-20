# Interfaces entre modules

Document de référence pour tous les échanges entre unités de calcul. Toute modification fait l'objet d'une
*pull request* relue par les modules concernés.

> **Statut : proposition du module communication (r5-comm), à valider en réunion.**
> Les valeurs marquées « à confirmer » dépendent d'un choix d'un autre module ou du *block design* Vivado.

## Synchronisation

| Élément | Valeur retenue | Justification |
|---|---|---|
| Base de temps commune | Impulsion `top_10us` du FPGA (`fpga/src/base_temps.vhd`) sur `pl_ps_irq0[0]` = interruption **121** ; `top_mli` sur `pl_ps_irq0[1]` = interruption **122** (voir « Interruptions PL → PS ») | Le FPGA cadence déjà le modèle électrique : tous les modules démarrent leur pas sur le même signal, sans dérive entre horloges |
| Pas du modèle électrique (FPGA) | 200 ns | Imposé par l'énoncé ; calcul mesuré : 130 ns |
| Pas du modèle mécanique (A53) | 10 µs, déclenché par l'interruption `top_10us` | Un pas mécanique par pas de synchronisation |
| Période de la boucle de courant (R5 cœur 0) | 50 µs, une période MLI (`TS_COURANT`, `ps_r5_controle/src/controle_params.h`), calée sur `top_mli` : interruption 122, ou interruption 121 avec `NUM_PAS % 5 == 0` | Le rapport cyclique n'est appliqué qu'au `top_mli` ; le `d` écrit après un `top_mli` s'applique au suivant, soit le retard d'une période MLI du bloc *Unit Delay* de Simulink |
| Période de la boucle de vitesse (R5 cœur 0) | 1 ms (`N_VITESSE` = 20 boucles de courant) | Valeurs du code de `ps_r5_controle` (PR #8) |
| Période MLI | 50 µs (20 kHz) | Le rapport cyclique n'est appliqué qu'au `top_mli` |
| Acquisition pour le PC (R5 cœur 1) | Tâche FreeRTOS périodique de 1 ms, sans interruption 10 µs | Lire 1 pas sur 100 réalise directement la décimation ; 100 000 interruptions/s sur le cœur FreeRTOS seraient inutiles |

Déroulement d'un pas de 10 µs :

1. Le FPGA émet `top_10us` et fige les valeurs de sortie dans ses registres (`IA`, `IL`, `NUM_PAS`).
2. L'A53 et le R5 cœur 0 reçoivent l'interruption et lisent `IA` dans les registres du FPGA ; le R5 cœur 0 lit aussi `IL`.
3. L'A53 calcule ω_m et ω_L, écrit `E` (f.c.é.m.) dans le FPGA et les vitesses en mémoire partagée. Le FPGA applique le nouveau `e` au `top_10us` suivant : retard d'exactement un pas, quelle que soit l'heure de l'écriture.
4. Tous les 5 pas (au `top_mli`, `NUM_PAS` multiple de 5), le R5 cœur 0 calcule `d` et l'écrit dans `RAPPORT` ; le FPGA l'applique au prochain `top_mli`.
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

## Registres AXI-Lite du FPGA (validés sur carte le 2026-12-19)

Adresse de base : **`0x8000_0000`** (`XPAR_BUCK_AXI_0_BASEADDR` dans `xparameters.h`), port maître `M_AXI_HPM0_LPD` du PS,
plage de 4 Ko. Tous les registres font 32 bits. Bloc : `fpga/src/buck_axi.vhd` ; *block design* : `vivado/bd_buck.tcl` ;
plateforme Vitis : `vivado/carte_axi_buck.xsa` (bitstream inclus).

| Décalage | Nom | Accès | Contenu |
|---|---|---|---|
| 0x00 | `IA_BAS` | lecture | bits 31..0 de `x_ia`, figés au `top_10us` |
| 0x04 | `IA_HAUT` | lecture | bits 47..32 de `x_ia`, étendus en signe sur 32 bits |
| 0x08 | `E_BAS` | écriture (relisible) | bits 31..0 de `e` |
| 0x0C | `E_HAUT` | écriture (relisible) | bits 47..32 de `e` ; l'écriture de ce mot valide la nouvelle valeur, appliquée au modèle au `top_10us` suivant |
| 0x10 | `RAPPORT` | écriture (relisible) | rapport cyclique 0 à 250 ; une valeur > 250 (sur 32 bits) est ramenée à 250 ; appliqué au `top_mli` suivant |
| 0x14 | `NUM_PAS` | lecture | compteur de pas de 10 µs, incrémenté à chaque `top_10us` ; multiple de 5 à chaque `top_mli` |
| 0x18 | `IL_BAS` | lecture | bits 31..0 de `x_il_neg` (= −i_Lb), figés au `top_10us` |
| 0x1C | `IL_HAUT` | lecture | bits 47..32 de `x_il_neg`, étendus en signe sur 32 bits |

Figer `IA` et `IL` au `top_10us` garantit que l'A53 et le R5 cœur 0 lisent la même valeur pendant tout le pas.

`IL` suit exactement le modèle de `IA` (même format, même instant de capture). Le FPGA fournit −i_Lb, l'état 0 de son modèle d'état ; le R5 cœur 0 retrouve le courant de l'inductance ainsi : `i_Lb_A = -(float)(int64_t)(((uint64_t)IL_HAUT << 32) | IL_BAS) / 4294967296.0f`.

Une écriture dans un registre en lecture seule est ignorée (réponse OKAY). Lire `BAS` puis `HAUT` dans le même pas : les deux
moitiés appartiennent alors au même état. Mesuré sur la carte (A53, `fpga/test_carte`) : une lecture AXI-Lite dure **280 ns**.

## Interruptions PL → PS (validées sur carte le 2026-12-19)

| Interruption GIC | Broche | Signal | Période | Nom dans le BSP |
|---|---|---|---|---|
| **121** | `pl_ps_irq0[0]` | `top_10us` | 10 µs | `XPS_FPGA0_INT_ID` |
| **122** | `pl_ps_irq0[1]` | `top_mli` | 50 µs | `XPS_FPGA1_INT_ID` |

- Les deux signaux sont des **impulsions de 10 ns** et tombent sur le même coup d'horloge tous les 5 pas (alignement voulu).
  Configurer chaque interruption utilisée **en front montant** (le `.xsa` la déclare au niveau haut par défaut) :
  `XScuGic_SetPriorityTriggerType(&gic, 121, 0xA0, 0x3);` (0x3 = front montant), avant `XScuGic_Enable`.
- A53 : interruption 121. R5 cœur 0 : **une seule** des deux (122, ou 121 avec `NUM_PAS % 5 == 0`) ; ne pas compter 5
  interruptions depuis son propre démarrage (phase arbitraire par rapport à la MLI). R5 cœur 1 : aucune.
- Essai sur carte (A53, 1 s) : 100 000 interruptions 121 et 20 000 interruptions 122 pour 100 000 pas, aucun saut de
  `NUM_PAS`, `NUM_PAS` multiple de 5 à chaque 122.

## Carte mémoire partagée

| Zone | Adresse de base | Taille | Utilisation | Attribut de cache |
|---|---|---|---|---|
| Échanges entre processeurs | `0x0700_0000` (DDR, comme l'exemple de l'enseignant) | 64 Ko | Structure `memoire_partagee_t` ci-dessous | Non cacheable sur A53 et R5 |

Cette zone doit être exclue des régions mémoire de chaque application (`lscript.ld`) pour qu'aucun programme n'y place ses variables.

### Répartition de la DDR entre les applications

Les quatre zones ne se chevauchent pas : chaque application règle sa région DDR dans son `lscript.ld`
(région `psu_ddr_0_MEM_0` pour l'A53, `psu_r5_ddr_0_MEM_0` pour les R5). Les mémoires TCM des R5 restent propres à
chaque cœur (mode séparé).

| Zone | Adresses | Taille | Région `lscript.ld` (*Base Address* / *Size*) |
|---|---|---|---|
| A53 (`ps_a53_mecanique`) | `0x0000_0000` – `0x06FF_FFFF` | 112 Mo | `0x00000000` / `0x07000000` |
| Mémoire partagée | `0x0700_0000` – `0x07FF_FFFF` (64 Ko utilisés) | 16 Mo réservés | aucune application |
| R5 cœur 0 (`ps_r5_controle`) | `0x0800_0000` – `0x0BFF_FFFF` | 64 Mo | `0x08000000` / `0x04000000` |
| R5 cœur 1 (`ps_r5_comm`) | `0x0C00_0000` – `0x0FFF_FFFF` | 64 Mo | `0x0C000000` / `0x04000000` |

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
