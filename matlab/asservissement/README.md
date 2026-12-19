# matlab/asservissement — Conception de la commande en cascade (Cortex-R5)

Modèles et scripts de conception de l'asservissement de vitesse : boucle de courant interne, boucle de vitesse externe.

| Fichier | Rôle |
|---|---|
| `parametres_asservissement.m` | Tous les paramètres (moteur, buck, mécanique, pas de calcul, gains). Exécuté par l'`InitFcn` des modèles. La variable `option_courant` choisit le réglage de la boucle de courant |
| `generer_matrices.m` | Discrétise les modèles d'état du buck (pas `Ts_elec`) et de la mécanique (pas `Ts_meca`) → `BUCK.mat`, `MEC.mat` (non versionnés, régénérés automatiquement) |
| `reglage_pi_courant.slx` | Modèle **moyen** du buck et de l'induit (linéaire, sans commutation) bouclé par le PI de courant, avec l'amortissement actif optionnel ; sert au réglage (*PID Tuner*) |
| `asservissement_cascade.slx` | Modèle complet multicadence : buck et MLI à 200 ns (comme le FPGA), mécanique à 10 µs (comme l'A53), contrôleur à sa cadence ; sert à la vérification |
| `validation_option_B/` | Vérification en Python de l'amortissement actif (pôles, robustesse, réponses temporelles) |

## Prérequis
- MATLAB / Simulink R2021a ou plus récent, Simscape Electrical, Simulink Control Design (pour *PID Tuner*).
- Le circuit `Buck_SPS.slx` fourni par l'enseignant (non versionné). Son emplacement est fixé par `dossier_prof`
  en tête de `parametres_asservissement.m`.

## Reproduire les résultats
1. Ouvrir MATLAB dans ce dossier.
2. Choisir le réglage de la boucle de courant dans `parametres_asservissement.m` (`option_courant`).
3. Ouvrir `reglage_pi_courant.slx` et lancer la simulation (échelon de consigne de 16,7 A à 21,7 A depuis le régime établi à 100 rad/s).

## Boucle de courant : réglages disponibles

| Réglage | Ka (Ω) | Kp (V/A) | Ki (V/(A·s)) | Établissement à 5 % | Dépassement |
|---|---|---|---|---|---|
| `A` : PI seul | 0 | ≈ 0 | 0,087 | 372 ms | 5,7 % |
| `B1` : PI + amortissement actif | 0,30 | 0,26 | 10 | 3,6 ms | 4,5 % |
| `B2` : PI + amortissement actif | 0,30 | 0,28 | 40 | 12,8 ms | 21,7 % |
| `B_tune` : PID Tuner avec amortissement actif | 0,30 | 0,1594 | 5,442 | 6,6 ms | 3,9 % |

Le filtre L-C du buck résonne à 323 Hz avec un amortissement quasi nul (ζ ≈ 0,001). Un PI seul doit rester très lent pour
ne pas l'exciter (réglage A). L'amortissement actif retire de la tension demandée le terme `Ka·(i_Lb − i_a)`, proportionnel
au courant du condensateur : il agit comme une résistance virtuelle en parallèle sur le condensateur et permet une boucle
de courant environ 100 fois plus rapide. Il nécessite la mesure de `i_Lb`.
