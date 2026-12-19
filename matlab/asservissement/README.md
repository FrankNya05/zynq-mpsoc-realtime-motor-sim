# matlab/asservissement — Conception de la commande en cascade (Cortex-R5)

Modèles et scripts de conception de l'asservissement de vitesse : boucle de courant interne, boucle de vitesse externe.

| Fichier | Rôle |
|---|---|
| `parametres_asservissement.m` | Tous les paramètres (moteur, buck, mécanique, pas de calcul, gains). Exécuté par l'`InitFcn` des modèles. La variable `option_courant` choisit le réglage de la boucle de courant |
| `generer_matrices.m` | Discrétise les modèles d'état du buck (pas `Ts_elec`) et de la mécanique (pas `Ts_meca`) → `BUCK.mat`, `MEC.mat` (non versionnés, régénérés automatiquement) |
| `reglage_pi_courant.slx` | Modèle **moyen** du buck et de l'induit (linéaire, sans commutation) bouclé par le PI de courant, avec l'amortissement actif optionnel ; sert au réglage (*PID Tuner*) |
| `reglage_pi_vitesse.slx` | Modèle moyen complet (boucle de courant + boucle de vitesse + mécanique à deux masses) avec compensation de la f.c.é.m. ; un *Manual Switch* remplace la boucle de courant par une boucle idéale (`ia = ia*`) pour le réglage du PI de vitesse |
| `asservissement_cascade.slx` | Modèle complet multicadence : buck commuté et MLI à 200 ns (comme le FPGA), mécanique à 10 µs (comme l'A53). Le sous-système `Controleur_R5` contient tout ce que calcule le R5 (référence du code C) ; démarrage à froid (états du procédé à zéro) |
| `validation_option_B/` | Vérification en Python de l'amortissement actif (pôles, robustesse, réponses temporelles) |

## Prérequis
- MATLAB / Simulink R2021a ou plus récent, Simscape Electrical, Simulink Control Design (pour *PID Tuner*).
- Le circuit `Buck_SPS.slx` fourni par l'enseignant (non versionné). Son emplacement est fixé par `dossier_prof`
  en tête de `parametres_asservissement.m`.

## Reproduire les résultats
1. Ouvrir MATLAB dans ce dossier.
2. Choisir le réglage de la boucle de courant dans `parametres_asservissement.m` (`option_courant`).
3. Ouvrir `reglage_pi_courant.slx` et lancer la simulation (échelon de consigne de 16,7 A à 21,7 A depuis le régime établi à 100 rad/s).
4. Ouvrir `reglage_pi_vitesse.slx` et lancer la simulation : départ moteur à l'arrêt, échelon de consigne 0 → 100 rad/s à 0,05 s,
   échelon de couple résistif 5 → 8 N·m à 1,5 s.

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

## Boucle de vitesse

- Période `Ts_vitesse` = 1 ms (20 périodes de la boucle de courant). Courant demandé limité à `I_max` = 50 A
  (sortie du PI saturée entre 0 et `Te_max` = ke·I_max, anti-windup par *clamping*) : le buck ne peut pas freiner.
- Compensation de la f.c.é.m. : `ke·ω_m` est ajouté à la tension demandée ; le PI de courant ne fournit que le complément.
- Réglage boucle par boucle : la boucle de vitesse est réglée avec *PID Tuner* en supposant la boucle de courant idéale
  (*Manual Switch* sur `ia*`), puis validée avec la boucle de courant réelle (B1). `Kp_w` = 1,57, `Ki_w` = 0,5315.
- Résultat (B1) : 0 → 100 rad/s en environ 0,7 s (limité par `I_max`), dépassement d'environ 2 % ; échelon de couple de +3 N·m :
  chute d'environ 3 rad/s, retour lent.
- Avec le réglage A, la cascade ne fonctionne pas : sans compensation, la tension ne monte pas assez vite pour suivre la f.c.é.m. ;
  avec compensation, la boucle oscille. L'option B est retenue.

## Validation sur le modèle commuté (`asservissement_cascade.slx`)

- `Controleur_R5` reçoit les mesures que le R5 recevra : ω_L*, ω_L, ω_m, i_a et `iL_neg`.
- **Convention de signe :** le premier état du modèle du buck (et la sortie `x_il_neg` du FPGA) vaut **−i_Lb**.
  Le contrôleur calcule `i_Lb = −iL_neg`. Avec le mauvais signe, l'amortissement actif devient une résistance négative
  et entretient la résonance du filtre.
- Résultat (B1, démarrage à froid) : la réponse de vitesse et de courant reproduit celle du modèle moyen
  (montée limitée à 50 A, dépassement d'environ 2 %, échelon de couple rejeté), sans résonance visible.
