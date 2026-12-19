# Validation de l'option B : amortissement actif de la boucle de courant

Scripts Python de vérification sur le **modèle moyen** du buck et de l'induit (pas de commutation).

| Fichier | Rôle |
|---|---|
| `modele.py` | Équations du modèle moyen (états i_Lb, v_C, i_a), discrétisation exacte au pas de la boucle de courant |
| `analyse.py` | Pôles de la boucle fermée (stabilité, amortissement) et recherche de gains |
| `robustesse.py` | Stabilité quand L, L_b et C_b varient de ±30 % |
| `simulation.py` | Échelon de consigne de courant, option A contre option B → `comparaison_A_B.png` et `.dat` |

Loi de commande B (toutes les 50 µs, commande appliquée au pas suivant) :

    v_a* = Kp·(i_a* − i_a) + I − Ka·(i_Lb − i_a)      d = sat(v_a* / Vdc, 0, 1)
    I    ← max(I + Ki·Ts·(i_a* − i_a), 0)  seulement si d n'est pas saturé

Le terme Ka·(i_Lb − i_a) réagit au courant du condensateur et agit comme une résistance virtuelle qui amortit la
résonance du filtre (323 Hz, ζ ≈ 0,001 sans amortissement).

Réglages préliminaires (échelon 16,7 → 21,7 A, depuis le régime établi à 100 rad/s) :

| Réglage | Ka (Ω) | Kp (V/A) | Ki (V/(A·s)) | Établissement à 5 % | Dépassement |
|---|---|---|---|---|---|
| A (PI seul, PID Tuner) | 0 | ≈ 0 | 0,087 | 372 ms | 5,7 % |
| B1 | 0,30 | 0,26 | 10 | 3,6 ms | 4,5 % |
| B2 | 0,30 | 0,28 | 40 | 12,8 ms | 21,7 % |

B1 suit mieux la consigne ; B2 corrige environ 4 fois plus vite une variation brusque de la f.c.é.m.
Le résultat A est identique à celui du modèle Simulink `reglage_pi_courant.slx` (pic 21,95 A à 0,33 s).

Lancer : `python simulation.py` (nécessite numpy, scipy, matplotlib).
