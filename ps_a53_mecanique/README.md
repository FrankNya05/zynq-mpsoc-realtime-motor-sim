# ps_a53_mecanique

Application bare-metal du Cortex-A53 : modèle mécanique à deux masses (rotor, arbre en torsion, charge) discrétisé
au pas de 10 µs. Reçoit le courant d'induit, calcule le couple électromagnétique et publie les vitesses.

Les sources de l'application sont dans `src/`.

# Modèle mécanique — Cortex-A53

## Objectif

Implémentation du modèle mécanique à trois états sur le Cortex-A53 de la ZUBoard 1CG, en bare-metal, avec une période de calcul de 10 µs.

## Travail réalisé

- Modélisation mécanique sous MATLAB.
- Discrétisation par la méthode de Tustin.
- Validation numérique avec `lsim`.
- Exportation des matrices vers le langage C.
- Implémentation et validation sur Cortex-A53.
- Optimisation du compilateur avec `-O2`.
- Exécution périodique à 100 kHz.
- Calcul de la force contre-électromotrice (FCEM).
- Intégration avec le FPGA (`vivado/carte_axi_buck.xsa`) : synchronisation sur l'interruption `top_10us`, lecture de `IA`, écriture de `E`, publication en mémoire partagée (19 déc.).
- Passage au modèle de `Matrix_mec.m` et du Simulink fournis : frottement `Bml` dans l'arbre (19 déc.).

## Modèle retenu : frottement dans l'arbre

Équations (états ω_m, ω_L, θ_s ; entrées Te = kt·i_a et T_L, appliqué à la charge) :

```
Jm·dω_m/dt = Te − Ks·θ_s − Bml·(ω_m − ω_L)
JL·dω_L/dt =      Ks·θ_s + Bml·(ω_m − ω_L) − T_L
dθ_s/dt    = ω_m − ω_L
```

Jm = 0,014 ; JL = 0,05 ; Ks = 0,3 ; Bml = 0,25 ; kt = ke = 0,3. La figure 3 de l'énoncé montre un frottement B·ω_L entre la charge et le bâti, mais `Matrix_mec.m` et le modèle Simulink fournis placent l'amortissement dans l'arbre. L'énoncé indique que « les équations associées sont fournies dans le modèle Simulink », et la validation se fait contre ce Simulink : c'est donc ce modèle qui est retenu (question posée à l'enseignant). La version précédente (frottement vers le bâti) est conservée dans le repère `v1.0-blocs-independants`.

Vérification sur PC : le modèle à 3 états donne les mêmes ω_m et ω_L que le `Matrix_mec.m` à 4 états de l'enseignant, à 1,8·10⁻⁹ rad/s près sur 2 s.

## Entrées et sorties

Entrées :
- Courant d'induit `ia` (A).
- Couple résistif `TL` (N·m).

Sorties :
- Vitesse du rotor `wm` (rad/s).
- Vitesse de la charge `wl` (rad/s).
- Angle de torsion `theta_s` (rad).
- Force contre-électromotrice `e` (V).

## Application (`src/main_integration.c`)

Toutes les 10 µs, sur l'interruption 121 (`top_10us`, réglée en front montant) :

1. lecture de `IA_BAS` puis `IA_HAUT` et de `NUM_PAS` (registres du FPGA à `0x8000_0000`) ;
2. lecture du couple résistif en mémoire partagée s'il a changé (entre 0 et 50 N·m), sinon 5 N·m ;
3. `Mechanical_Step(ia, TL, &sorties)` ;
4. écriture de e = 0,3·ω_m en Q16.32 dans `E_BAS` puis `E_HAUT` ;
5. écriture de `i_a_A`, `omega_m_rad_s`, `omega_L_rad_s` puis `num_pas` à `0x0700_0000` (zone non cacheable).

Aucun affichage pendant la boucle. Le temps de calcul, le retard après l'interruption, les tops manqués, les sauts de `NUM_PAS` et les dépassements sont mesurés.

| Mode (symbole de compilation) | Rapport cyclique | Durée |
|---|---|---|
| TEST (par défaut) | écrit par l'A53 : 125 (50 %) | 10 s, puis bilan sur la console série |
| `MODE_EQUIPE` | écrit par le R5 cœur 0 | sans fin, sans affichage |

En `MODE_EQUIPE`, le démarrage est synchronisé sur le R5 : tant que `RAPPORT` (relu) vaut 0, `Mechanical_Step` n'est pas appelé (mécanique au repos, e = 0), mais `num_pas` et `i_a` sont publiés normalement. Dès que `RAPPORT` est non nul (premier calcul du R5), le modèle est réinitialisé au repos avec le i_a et le TL du moment, puis tourne ; `RAPPORT` n'est plus relu. Sans cela, la charge de 5 N·m faisait tourner l'arbre en sens inverse (ω_L ≈ −6 rad/s) pendant les ~80 ms qui précèdent la première commande.

`src/lscript.ld` : DDR de l'A53 de `0x0000_0000` à `0x06FF_FFFF` (base `0x00000000`, taille `0x07000000`), selon la répartition de la DDR de `docs/interfaces.md` : mémoire partagée à `0x0700_0000`, R5 cœur 0 à `0x0800_0000`, R5 cœur 1 à `0x0C00_0000`.

Lancement dans Vitis 2022.2 : plateforme créée à partir de `vivado/carte_axi_buck.xsa`, domaine *standalone* sur `psu_cortexa53_0`, compilation -O2. Configuration de lancement : *Reset entire system*, *Program FPGA*, *Run psu_init* et *PL Powerup* cochés, *Use FSBL flow* décoché (aucun FSBL dans la plateforme).

## Résultats de l'intégration avec le FPGA (19 déc., mode TEST)

Rapport cyclique de 125 (50 %), T_L = 5 N·m, 1 000 000 de pas (10 s).

| Grandeur à t = 10 s | Carte | Calcul sur PC (FPGA au bit près + modèle) |
|---|---:|---:|
| i_a | 16,6665 A | 16,6667 A |
| ω_m | 166,1067 rad/s | 166,1067 rad/s |
| ω_L | 166,1067 rad/s | 166,1067 rad/s |
| e | 49,8320 V | 49,8320 V |

| Indicateur | Résultat |
|---|---:|
| Pas complet (lecture `IA`, modèle, écriture `E`, mémoire partagée) | 1,90 µs en moyenne, 3,19 µs au maximum |
| Retard entre l'interruption et le début du calcul | 0,45 µs au maximum |
| Tops manqués, sauts de `NUM_PAS`, dépassements du pas | 0, 0, 0 |

En régime établi, Te = T_L (i_a = 5 / 0,3 = 16,67 A). La mémoire partagée, relue par le JTAG à la fin de l'essai, contient les mêmes valeurs. Ce montage vérifie aussi sur la carte l'effet de e sur le modèle du FPGA : sans e, le courant ne se stabiliserait pas.

## Résultats du test autonome (sans FPGA, ancien modèle)

Test indépendant de 30 secondes sur la ZUBoard, avant l'intégration (programme `helloworld.c`, retiré de `src/`, disponible dans le repère `v1.0-blocs-independants`).

| Indicateur | Résultat |
|---|---:|
| Nombre d'échantillons | 3 000 001 |
| Période imposée | 10 µs |
| Période moyenne | 10 µs |
| Temps moyen de calcul | 0,500405 µs |
| Temps maximal observé | 1,36 µs |
| Gigue maximale | 0,30 µs |
| Retard maximal | 0,33 µs |
| Échéances manquées | 0 |
| FCEM finale | 4,800394 V |

Les valeurs finales obtenues sur le Cortex-A53 sont conformes à celles du modèle MATLAB adapté.

## Organisation

- `src/` : sources C de l'application embarquée.
- `matlab/` : scripts de modélisation, simulation et exportation des matrices.

## Environnement

- MATLAB R2024b.
- Vitis IDE 2022.2.
- Cortex-A53, standalone, 64 bits.
- ZUBoard 1CG.

## Travail restant

- Essai de la boucle complète avec le R5 cœur 0 (mode `MODE_EQUIPE`).
- Confirmation par l'enseignant de la position du frottement.
- `matlab/Test_modele_mecanique.m` : sa valeur théorique de régime, (Te − T_L) / B, correspond à l'ancien modèle et est à revoir ; la comparaison avec `lsim` reste valable.
- Validation contre le Simulink : i_a(t) et ω_L(t) pour un échelon de consigne et un échelon de couple résistif.

Le maximum temporel mesuré constitue un résultat expérimental et non un WCET garanti.

## Responsable

Fulbert Agossou — Partie 1.2, modèle mécanique.
