"""
vecteurs_assemblage.py  -  Projet GEI1093

Genere vecteurs_top.txt, la reference du banc d'essai tb_buck_top.
Difference avec vecteurs_buck.txt : ici la commande gw n'est pas donnee,
elle doit etre fabriquee par le FPGA lui-meme (base_temps + gen_mli) a partir
du rapport cyclique demande. On verifie donc l'assemblage des trois blocs.

Comportement reproduit apres le reset :
  - le premier top de 200 ns arrive avec le compteur MLI a 1 ;
  - jusqu'au premier debut de periode MLI (249 pas), le rapport applique vaut 0 ;
  - ensuite le rapport demande est memorise a chaque debut de periode.

Une ligne par pas :  rapport_in  e  gw  x1  x2  x3  sw   (tout en binaire)
  rapport_in, e : entrees a presenter pour ce pas
  gw            : commande de S attendue pendant ce pas
  x1, x2, x3, sw: etat et diode attendus apres ce pas

Utilisation : python vecteurs_assemblage.py
"""
import os
import modele_bit_a_bit as m

# (nombre de periodes MLI, rapport demande 0..250, e en volts)
SCENARIO_TOP = [
    (3, 125,  0.0),
    (3, 125, 40.0),
    (4,   0, 40.0),
    (3, 250, 40.0),
    (3,  60, 49.8),
]

if __name__ == "__main__":
    Aj, Bj, Cj, Dj = m.charger_matrices()
    A, B, C1, D1 = m.quantifier(Aj, Bj, Cj, Dj)
    vs_i, seuil_i = m.vers_entier(m.VS_REEL), m.vers_entier(m.SEUIL_REEL)

    x, sw = [0, 0, 0], 0
    lignes = []

    def un_pas(rapport_in, e, gw):
        global x, sw
        e_i = m.vers_entier(e)
        x, sw = m.pas_entier(x, [vs_i, e_i], gw, sw, A, B, C1, D1, seuil_i)
        lignes.append((rapport_in, e_i, gw, x[0], x[1], x[2], sw))

    # Avant le premier debut de periode : compteur de 1 a 249, rapport applique = 0
    r0, e0 = SCENARIO_TOP[0][1], SCENARIO_TOP[0][2]
    for cnt in range(1, m.N_PAS_MLI):
        un_pas(r0, e0, 0)

    # Periodes MLI completes
    for (n_per, rapport, e) in SCENARIO_TOP:
        applique = min(rapport, m.N_PAS_MLI)
        for _ in range(n_per):
            for cnt in range(m.N_PAS_MLI):
                un_pas(rapport, e, 1 if cnt < applique else 0)

    chemin = os.path.join(m.ICI, "vecteurs_top.txt")
    with open(chemin, "w", newline="\n") as f:
        for (r, e_i, gw, x1, x2, x3, s) in lignes:
            f.write("%s %s %d %s %s %s %d\n" % (m.binaire(r, 8), m.binaire(e_i, m.W_ETAT), gw,
                    m.binaire(x1, m.W_ETAT), m.binaire(x2, m.W_ETAT), m.binaire(x3, m.W_ETAT), s))
    print("Pas ecrits : %d (%.3f ms) dans vecteurs_top.txt" % (len(lignes), len(lignes) * 200e-9 * 1e3))
