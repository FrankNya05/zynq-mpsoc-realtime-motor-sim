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

## Vérification

`test_pc/` : banc d'essai sur PC qui compare le code C à Simulink en rejouant les entrées enregistrées.
