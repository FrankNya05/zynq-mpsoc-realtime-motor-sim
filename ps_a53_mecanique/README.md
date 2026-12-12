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

## Entrées et sorties

Entrées :
- Courant d'induit `ia` (A).
- Couple résistif `TL` (N·m).

Sorties :
- Vitesse du rotor `wm` (rad/s).
- Vitesse de la charge `wl` (rad/s).
- Angle de torsion `theta_s` (rad).
- Force contre-électromotrice `e` (V).

## Résultats expérimentaux

Test indépendant de 30 secondes sur la ZUBoard.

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

- Communication AXI-Lite avec le FPGA.
- Communication par mémoire partagée.
- Synchronisation par interruption `top_10us`.
- Confirmation des hypothèses mécaniques.
- Validation numérique et temporelle du système intégré.

Le maximum temporel mesuré constitue un résultat expérimental et non un WCET garanti. Les tests actuels utilisent des entrées imposées et une synchronisation locale.

## Responsable

Fulbert Agossou — Partie 1.2, modèle mécanique.
