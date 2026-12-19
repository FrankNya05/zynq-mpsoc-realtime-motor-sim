# ps_r5_controle

Application du Cortex-R5 cœur 0 (mode séparé) : commande en cascade du moteur.

- Boucle de vitesse externe : régulateur PI, période 1 ms (20 boucles de courant), couple demandé borné entre 0 et ke·50 A
- Boucle de courant interne : régulateur PI à intégrateur saturé à 0, amortissement actif `Ka·(i_Lb − i_a)`,
  compensation de la f.c.é.m. `ke·ω_m`, rapport cyclique borné entre 0 et 1
- Transmission du rapport cyclique au générateur MLI 20 kHz du FPGA (registre `RAPPORT`, 0 à 250)

## Sources (`src/`)

Code portable, sans dépendance au matériel : il se compile tel quel sur PC et sur le R5.

| Fichier | Rôle |
|---|---|
| `pi.h`, `pi.c` | Régulateur PI discret (Forward Euler, saturation, anti-windup par *clamping*), identique au bloc Simulink |
| `controle.h`, `controle.c` | Cascade complète : traduction ligne à ligne du sous-système `Controleur_R5` |
| `controle_params.h` | Gains et constantes, recopiés de `matlab/asservissement/parametres_asservissement.m` |

Convention de signe : le FPGA fournit `x_il_neg` = −i_Lb ; le contrôleur reçoit cette valeur (`i_L_neg`) et calcule
`i_Lb = −i_L_neg`.

Le retard d'une période MLI (bloc *Unit Delay* de Simulink) n'est pas dans le code : il est réalisé par le matériel,
le FPGA appliquant le rapport écrit au `top_mli` suivant.

## Application R5 (`r5/`)

| Fichier | Rôle |
|---|---|
| `main.c` | Application bare-metal du R5 cœur 0 : interruption du timer TTC0 à 20 kHz → `controle_pas()` ; mesure au compteur de cycles de la durée de calcul et de la période ; résultats envoyés par l'UART à la fin de l'essai. `ESSAI_REJEU` choisit les mesures : journal Simulink (1) ou valeurs fixes (0) |
| `generer_journal_c.py` | Convertit `test_pc/journal_controleur.csv` (journal Simulink) en `journal_simulink.c/.h` (générés, non versionnés) |
| `analyse_temps.py` | Essai de temps (`ESSAI_REJEU = 0`) : histogrammes de durée et de période (`temps_execution_r5.png`) |
| `analyse_rejeu.py` | Test unitaire (`ESSAI_REJEU = 1`) : d calculé par le R5 superposé à celui de Simulink, écart et temps (`rejeu_r5_simulink.png`) |

Projet Vitis 2022.2 (non versionné) : plateforme créée à partir du XSA de l'exemple de l'enseignant, domaine
*standalone* sur `psu_cortexr5_0`, application dont les sources sont des **liens** vers `src/` et `r5/main.c`
(une seule copie du code, celle du dépôt).

Provisoire : la source d'interruption (TTC0) et les fonctions `lire_mesures()` / `ecrire_rapport()` seront remplacées
à l'intégration (interruption `top_10us` du FPGA, registres AXI-Lite, mémoire partagée).

## Vérification

`test_pc/` : banc d'essai sur PC qui compare le code C à Simulink en rejouant les entrées enregistrées.
