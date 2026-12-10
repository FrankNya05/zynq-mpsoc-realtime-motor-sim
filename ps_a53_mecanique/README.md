# ps_a53_mecanique

Application bare-metal du Cortex-A53 : modèle mécanique à deux masses (rotor, arbre en torsion, charge) discrétisé
au pas de 10 µs. Reçoit le courant d'induit, calcule le couple électromagnétique et publie les vitesses.

Responsable : Agossou Fulbert (point 1.2 de l'énoncé).

## Modèle

État `x = [ω_m ; ω_L ; θ_s]` (θ_s = θ_m − θ_L, torsion de l'arbre), entrée `u = [T_e ; T_L]` avec `T_e = k_t·i_a`.

```
J_m·dω_m/dt = T_e − K_s·θ_s − B_ml·(ω_m − ω_L)
J_L·dω_L/dt =       K_s·θ_s + B_ml·(ω_m − ω_L) − T_L      (T_L sur la charge, figure 3 de l'énoncé)
dθ_s/dt     = ω_m − ω_L
```

J_m = 0,014 kg·m², J_L = 0,05 kg·m², B_ml = 0,25 N·m·s/rad, K_s = 0,3 N·m/rad, k_t = k_e = 0,3 (InitFcn du modèle Simulink).

Discrétisation de Tustin écrite explicitement pour garder l'état physique : `A_d = (I − A·T_s/2)⁻¹(I + A·T_s/2)`,
`B_d = (I − A·T_s/2)⁻¹·B·T_s`, `T_s = 10 µs`. Calcul en `double` : `A_d` est presque l'identité et le `float` perd
0,3 rad/s en 3 s. Un pas = 15 multiplications-additions, sans boucle ni branchement.

Pourquoi 3 états et non les 4 de `Matrix_mec.m` (θ_m, θ_L, ω_m, ω_L) : le modèle Simulink fourni applique
`mod(θ, 2π)` séparément à θ_m et θ_L, alors que le ressort a besoin de θ_m − θ_L. Avec K_s = 0,3 N·m/rad la torsion
atteint environ 17 rad (5 N·m / 0,3), et l'écart dépasse un tour : erreur de K_s·2π par tour sur le couple de l'arbre.
θ_s comme état supprime le défaut (c'est aussi l'état demandé par l'énoncé).

## Fichiers

| Fichier | Rôle |
|---|---|
| `src/mech_model.h`, `src/mech_model.c` | modèle : `mech_init()`, `mech_step(i_a, T_L)` ; code C portable (sans dépendance Xilinx) |
| `src/mech_matrices.h` | `A_d`, `B_d` générés (Tustin, 10 µs) ; variantes T_L sur la charge / sur le rotor |
| `src/interfaces_a53.h` | registres du FPGA, format Q16.32, `memoire_partagee_t` : **repris de `docs/interfaces.md`** |
| `src/main.c` | application : synchronisation sur `top_10us`, échanges FPGA / mémoire partagée, mesure du temps |
| `src/lscript.ld` | script de liaison Vitis ; DDR de l'A53 à partir de `0x0800_0000` (zone partagée exclue) |
| `src/doublure_fpga.c`, `.h` | mode `DOUBLURE_FPGA` : l'A53 calcule le buck à la place du FPGA (voir plus bas) |
| `src/buck_coeffs_doublure.h` | coefficients de `fpga/src/buck_coeffs_pkg.vhd` convertis de Q.32 en `double` (généré) |

## Pas de 10 µs (`main.c`)

1. Attente de `top_10us` (interruption `pl_ps_irq0`, ISR minimale ; ou scrutation de `NUM_PAS` avec `SYNC_PAR_IRQ=0`).
2. Lecture de `NUM_PAS`, `IA_BAS`, `IA_HAUT` (figés au `top_10us`) → `i_a` ; lecture de `couple_resistif_N_m`
   si `compteur_consignes ≠ 0` (sinon 5 N·m).
3. `mech_step()`.
4. Écriture de `e = 0,3·ω_m` en Q16.32 : `E_BAS` puis `E_HAUT` (qui valide la valeur).
5. Mémoire partagée : `i_a_A`, `omega_m_rad_s`, `omega_L_rad_s`, barrière `dmb`, puis `num_pas` **en dernier**.

Diagnostic temporel (durée du pas, pire cas, latence ISR → calcul, pas manqués) dans la variable `g_diag`,
lisible au débogueur. Aucun affichage console dans la boucle.

## Mode `DOUBLURE_FPGA` : tester R5 + réseau + PC sans le `.xsa` du FPGA

Tant que le FPGA n'a pas son interface AXI-Lite, l'A53 peut **jouer le rôle du FPGA** :

- il cadence lui-même les pas de 10 µs (compteur générique, pas d'interruption) ;
- à chaque pas, il calcule le modèle mécanique, publie `i_a_A`, `omega_m_rad_s`, `omega_L_rad_s` puis `num_pas`
  en mémoire partagée **exactement comme en mode normal** ;
- puis il calcule le buck sur les 10 µs suivants (50 sous-pas de 200 ns, MLI 20 kHz, mêmes coefficients et même
  algorithme que `fpga/sim/modele_bit_a_bit.py`, en `double`) avec le **`rapport` lu en mémoire partagée**.

Écart avec le modèle entier au bit près du FPGA : 1·10⁻⁷ A sur `i_a` en boucle ouverte, 0,0 rad/s sur ω_L en boucle
fermée sur 12 s. Sur la carte : pas complet de 4,0 µs au pire (40 % de 10 µs), aucun pas manqué.

**Attention :** la mémoire partagée n'est pas initialisée à la mise sous tension. Le R5 cœur 1 doit écrire
`couple_resistif_N_m` puis `compteur_consignes` au démarrage, et le R5 cœur 0 doit écrire `rapport = 0`.
L'A53 ignore un couple hors de [0 ; 50] N·m.

Ce que les autres modules font dans ce mode :

| Module | En mode normal | En mode doublure |
|---|---|---|
| r5-controle | lit `IA` dans les registres, écrit `RAPPORT` dans le registre **et** en mémoire partagée | lit `i_a_A` en mémoire partagée, écrit `rapport` en mémoire partagée (déjà prévu par le contrat) |
| r5-controle | se synchronise sur `top_10us` | se synchronise en scrutant `num_pas` en mémoire partagée |
| r5-comm, PC | inchangé | inchangé |

Activer : symbole `DOUBLURE_FPGA` dans Vitis (le `.xsa` « PS seulement » suffit, aucun bitstream requis).

## Compiler et lancer (Vitis 2022.2)

- Plateforme : `.xsa` du *block design* de l'équipe (en attendant : `.xsa` « PS seulement » du labo 2),
  processeur `psu_cortexa53_0`, système **standalone**, 64 bits, BSP par défaut.
- Application vide (C), copier `src/` ; optimisation `-O2`.
- Symboles : `BENCH_ONLY` (mesure seule, carte sans bitstream), `SYNC_PAR_IRQ=0` (scrutation),
  `FPGA_BASE_ADDR=<XPAR_..._BASEADDR>` tant que l'adresse n'est pas fixée.
- Lancement JTAG avec `psu_init` (pas de FSBL) : `main.c` démarre lui-même le compteur système (IOU_SCNTRS)
  et le compteur de cycles, comme le module `timing_a53` du labo 2.

## Tests effectués

| Test | Résultat |
|---|---|
| Modèle discret vs continu (RK4 à 0,1 µs), 3 s | erreur max 9·10⁻⁸ rad/s |
| Accélération d'ensemble (T_e − T_L)/(J_m + J_L) | 156,250 rad/s² (théorie 156,250) |
| 3 états ≡ 4 états de `Matrix_mec.m` sans modulo | écart 9·10⁻⁹ rad/s |
| Matrices recalculées dans MATLAB R2024b | identiques (2·10⁻¹⁶) |
| **Carte (2 déc. 2026)**, A53 à 1,2 GHz, 200 000 pas, IRQ masquées | `mech_step` : 63 cycles (52 ns) typique, **max 516 ns** (5,3 % de 10 µs), 1,47 µs cache froid ; résultat identique au PC |
| **Carte (9 déc. 2026)**, version conforme à `docs/interfaces.md`, programme à `0x0800_0000` | compile avec le BSP Vitis ; `mech_step` 63 cycles typique, max 72 cycles ; résultat identique au PC |
| **Carte (10 déc. 2026), mode `DOUBLURE_FPGA`**, `rapport` = 75/250 et T_L = 5 N·m écrits en mémoire partagée | i_a = 16,667 A, ω_L = 99,440 rad/s (valeurs attendues sur PC : 16,667 A et 99,440 rad/s) ; 1 495 211 pas, **0 pas manqué** ; pas complet (mécanique + buck) **3,6 µs en moyenne, 4,0 µs au pire (40 % du pas)** |
| **Co-simulation** avec les coefficients de `fpga/src/buck_coeffs_pkg.vhd` (calcul entier au bit près, 200 ns, MLI 250 pas) + ce code, formats Q16.32 de `docs/interfaces.md`, PI de vitesse et de courant | échelon 0 → 100 rad/s puis T_L 5 → 15 N·m : ω_L identique à la simulation en flottant à 0,14 rad/s près sur 12 s |

## Points à confirmer

- Adresse de base des registres et numéro d'interruption (block design).
- Découpage de la DDR avec les applications R5 (proposé : R5 sous `0x0700_0000`).
- Frottement : B·ω_L de la charge vers le bâti (figure 3) ou B_ml dans l'arbre (Simulink, retenu). Question au prof.
