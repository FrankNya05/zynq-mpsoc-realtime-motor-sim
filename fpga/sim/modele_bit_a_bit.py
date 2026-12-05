"""
modele_bit_a_bit.py  -  Projet GEI1093, coeur buck du FPGA

Ce script refait le calcul du buck EXACTEMENT comme le fera le FPGA :
uniquement des entiers, memes formats, memes arrondis.

Il produit trois choses :
  1) buck_coeffs_pkg.vhd : les coefficients sous forme de constantes VHDL
  2) vecteurs_buck.txt   : pour chaque pas de 200 ns, les entrees et les
                           sorties attendues (reference du banc d'essai)
  3) un bilan a l'ecran  : ecart entre ce modele en entiers et le calcul
                           en nombres reels (comme ref_buck_200ns.m)

Formats (nombres signes, complement a deux) :
  etats x et entrees u : 48 bits dont 32 apres la virgule
  coefficients         : 44 bits dont 32 apres la virgule

Utilisation :  python modele_bit_a_bit.py
Prerequis   :  pip install numpy scipy
"""
import os
import numpy as np
import scipy.io as sio

# ----------------------------------------------------------------------------
# 1) Formats
# ----------------------------------------------------------------------------
NF       = 32            # bits apres la virgule (etats, entrees, coefficients)
W_ETAT   = 48            # largeur des etats et des entrees
W_COEF   = 44            # largeur des coefficients
UN       = 1 << NF       # valeur entiere qui represente 1.0
DEMI     = 1 << (NF - 1) # sert a arrondir au plus proche
ETAT_MAX = (1 << (W_ETAT - 1)) - 1
ETAT_MIN = -(1 << (W_ETAT - 1))
COEF_MAX = (1 << (W_COEF - 1)) - 1
COEF_MIN = -(1 << (W_COEF - 1))

VS_REEL    = 100.0       # tension de source [V]
SEUIL_REEL = 0.1         # seuil de la diode [V] (modele enseignant)
N_PAS_MLI  = 250         # pas de 200 ns par periode MLI

ICI      = os.path.dirname(os.path.abspath(__file__))
BUCK_MAT = os.path.join(ICI, "..", "OneDrive_1_13-11-2026", "Fichier matlab",
                        "Buck matrice", "BUCK.mat")


def vers_entier(valeur):
    """Nombre reel -> entier avec NF bits apres la virgule (arrondi au plus proche)."""
    return int(round(float(valeur) * UN))


def vers_reel(entier):
    """Entier avec NF bits apres la virgule -> nombre reel."""
    return entier / UN


def saturer(v):
    """Limite un entier a la plage d'un etat de 48 bits."""
    return max(ETAT_MIN, min(ETAT_MAX, v))


# ----------------------------------------------------------------------------
# 2) Lecture des matrices et conversion des coefficients en entiers
# ----------------------------------------------------------------------------
def charger_matrices():
    m = sio.loadmat(BUCK_MAT)
    Aj, Bj, Cj, Dj = m["Aj"], m["Bj"], m["Cj"], m["Dj"]
    assert Aj.shape == (12, 3) and Bj.shape == (12, 2)
    # Verification du pas : en combinaison 3, A(1,2) vaut environ Ts/Lb = 0.002
    assert abs(Aj[6, 1] - 0.002) < 1e-5, "BUCK.mat ne semble pas etre a 200 ns"
    return Aj, Bj, Cj, Dj


def quantifier(Aj, Bj, Cj, Dj):
    """Retourne les coefficients entiers, ranges par mode 0..3."""
    A  = [[[vers_entier(Aj[3*m + i, j]) for j in range(3)] for i in range(3)] for m in range(4)]
    B  = [[[vers_entier(Bj[3*m + i, k]) for k in range(2)] for i in range(3)] for m in range(4)]
    C1 = [[vers_entier(Cj[3*m, j]) for j in range(3)] for m in range(4)]   # ligne V_diode
    D1 = [[vers_entier(Dj[3*m, k]) for k in range(2)] for m in range(4)]
    for bloc in (A, B, C1, D1):
        for v in np.array(bloc, dtype=object).flatten():
            assert COEF_MIN <= v <= COEF_MAX, "coefficient hors du format 44 bits"
    return A, B, C1, D1


# ----------------------------------------------------------------------------
# 3) Un pas de calcul, en entiers (c'est ce que le FPGA doit reproduire)
# ----------------------------------------------------------------------------
def pas_entier(x, u, gw, sw, A, B, C1, D1, seuil):
    """
    x  : [x1, x2, x3] entiers (x1 = -iL, x2 = vC, x3 = ia)
    u  : [Vs, e] entiers
    gw : commande de S (0 ou 1) ; sw : etat de la diode au pas precedent
    Retourne (nouvel x, nouvel sw).
    """
    # a) jeu provisoire, avec la diode du pas precedent
    mode = 2 * gw + sw
    # b) V_diode : somme exacte des 5 produits (64 bits apres la virgule)
    acc = sum(C1[mode][j] * x[j] for j in range(3)) + sum(D1[mode][k] * u[k] for k in range(2))
    # c) test de la diode : V_diode <= 0.1 V
    sw = 1 if acc <= (seuil << NF) else 0
    # d) jeu corrige
    mode = 2 * gw + sw
    # e) nouvel etat : somme exacte, arrondi au plus proche, saturation
    xn = []
    for i in range(3):
        acc = sum(A[mode][i][j] * x[j] for j in range(3)) + sum(B[mode][i][k] * u[k] for k in range(2))
        xn.append(saturer((acc + DEMI) >> NF))
    return xn, sw


def pas_reel(x, u, gw, sw, Aj, Bj, Cj, Dj):
    """Le meme pas en nombres reels (identique a ref_buck_200ns.m)."""
    r = 3 * (2 * gw + sw)
    y1 = Cj[r] @ x + Dj[r] @ u
    sw = 1 if y1 <= SEUIL_REEL else 0
    r = 3 * (2 * gw + sw)
    return Aj[r:r+3] @ x + Bj[r:r+3] @ u, sw


# ----------------------------------------------------------------------------
# 4) Scenario d'essai : (nombre de periodes MLI, rapport 0..250, e en volts)
# ----------------------------------------------------------------------------
SCENARIO = [
    (10, 125,  0.0),   # demarrage depuis zero, moteur a l'arret
    (10, 125, 40.0),   # le moteur tourne
    (15,   0, 40.0),   # S toujours ouvert : roue libre, puis courant inverse
    (10, 250, 40.0),   # S toujours ferme
    ( 5,  60, 49.8),   # faible rapport cyclique
]


def derouler(A, B, C1, D1, Aj, Bj, Cj, Dj):
    vs_i, seuil_i = vers_entier(VS_REEL), vers_entier(SEUIL_REEL)
    x_i, sw_i = [0, 0, 0], 0
    x_r, sw_r = np.zeros(3), 0
    lignes, modes = [], [0, 0, 0, 0]
    ecart_max, diff_sw = np.zeros(3), 0
    val_max = np.zeros(3)

    for (n_per, rapport, e) in SCENARIO:
        e_i = vers_entier(e)
        for _ in range(n_per):
            for cnt in range(N_PAS_MLI):
                gw = 1 if cnt < rapport else 0
                x_i, sw_i = pas_entier(x_i, [vs_i, e_i], gw, sw_i, A, B, C1, D1, seuil_i)
                x_r, sw_r = pas_reel(x_r, np.array([VS_REEL, e]), gw, sw_r, Aj, Bj, Cj, Dj)
                modes[2 * gw + sw_i] += 1
                diff_sw += int(sw_i != sw_r)
                xr_i = np.array([vers_reel(v) for v in x_i])
                ecart_max = np.maximum(ecart_max, np.abs(xr_i - x_r))
                val_max = np.maximum(val_max, np.abs(xr_i))
                lignes.append((gw, e_i, x_i[0], x_i[1], x_i[2], sw_i))
    return lignes, modes, ecart_max, diff_sw, val_max


# ----------------------------------------------------------------------------
# 5) Ecriture des fichiers
# ----------------------------------------------------------------------------
def binaire(v, largeur):
    """Entier signe -> chaine de '0' et '1' en complement a deux."""
    return format(v & ((1 << largeur) - 1), "0%db" % largeur)


def hexa(v, largeur):
    return format(v & ((1 << largeur) - 1), "0%dX" % (largeur // 4))


def ecrire_vecteurs(lignes, chemin):
    # Une ligne par pas : gw  e  x1  x2  x3  sw   (tout en binaire)
    with open(chemin, "w", newline="\n") as f:
        for (gw, e_i, x1, x2, x3, sw) in lignes:
            f.write("%d %s %s %s %s %d\n" % (gw, binaire(e_i, W_ETAT), binaire(x1, W_ETAT),
                                             binaire(x2, W_ETAT), binaire(x3, W_ETAT), sw))


def ecrire_paquet(A, B, C1, D1, chemin):
    def c(v):
        return 'x"%s"' % hexa(v, W_COEF)
    L = []
    L.append("-- buck_coeffs_pkg.vhd : FICHIER GENERE par modele_bit_a_bit.py, ne pas modifier a la main.")
    L.append("-- Coefficients du buck a 200 ns (BUCK.mat), en virgule fixe.")
    L.append("--   coefficients : signes, %d bits dont %d apres la virgule" % (W_COEF, NF))
    L.append("--   etats/entrees: signes, %d bits dont %d apres la virgule" % (W_ETAT, NF))
    L.append("-- Indice de mode = 2*gw + sw : 0 = S ouvert/D bloquee, 1 = S ouvert/D passante,")
    L.append("--                              2 = S ferme/D bloquee,  3 = S ferme/D passante.")
    L.append("-- Etats : 0 = -iL, 1 = vC, 2 = ia.   Entrees : 0 = Vs, 1 = e.")
    L.append("library IEEE;")
    L.append("use IEEE.STD_LOGIC_1164.ALL;")
    L.append("use IEEE.NUMERIC_STD.ALL;")
    L.append("")
    L.append("package buck_coeffs_pkg is")
    L.append("")
    L.append("    constant NF     : natural := %d;   -- bits apres la virgule" % NF)
    L.append("    constant W_ETAT : natural := %d;   -- largeur des etats et entrees" % W_ETAT)
    L.append("    constant W_COEF : natural := %d;   -- largeur des coefficients" % W_COEF)
    L.append("")
    L.append("    subtype t_etat is signed(W_ETAT - 1 downto 0);")
    L.append("    subtype t_coef is signed(W_COEF - 1 downto 0);")
    L.append("")
    L.append("    type t_mat_a  is array (0 to 3, 0 to 2, 0 to 2) of t_coef;  -- (mode, ligne, colonne)")
    L.append("    type t_mat_b  is array (0 to 3, 0 to 2, 0 to 1) of t_coef;")
    L.append("    type t_mat_c1 is array (0 to 3, 0 to 2) of t_coef;          -- ligne V_diode de C")
    L.append("    type t_mat_d1 is array (0 to 3, 0 to 1) of t_coef;          -- ligne V_diode de D")
    L.append("")
    L.append('    constant VS_FIXE    : t_etat := x"%s";   -- %g V' % (hexa(vers_entier(VS_REEL), W_ETAT), VS_REEL))
    L.append('    constant SEUIL_FIXE : t_etat := x"%s";   -- %g V' % (hexa(vers_entier(SEUIL_REEL), W_ETAT), SEUIL_REEL))
    L.append("")
    L.append("    constant MAT_A : t_mat_a := (")
    for m in range(4):
        rangs = ["(" + ", ".join(c(A[m][i][j]) for j in range(3)) + ")" for i in range(3)]
        L.append("        %d => (%s)%s" % (m, (",\n" + " " * 14).join(rangs), "," if m < 3 else ""))
    L.append("    );")
    L.append("")
    L.append("    constant MAT_B : t_mat_b := (")
    for m in range(4):
        rangs = ["(" + ", ".join(c(B[m][i][k]) for k in range(2)) + ")" for i in range(3)]
        L.append("        %d => (%s)%s" % (m, (",\n" + " " * 14).join(rangs), "," if m < 3 else ""))
    L.append("    );")
    L.append("")
    L.append("    constant MAT_C1 : t_mat_c1 := (")
    for m in range(4):
        L.append("        %d => (%s)%s" % (m, ", ".join(c(C1[m][j]) for j in range(3)), "," if m < 3 else ""))
    L.append("    );")
    L.append("")
    L.append("    constant MAT_D1 : t_mat_d1 := (")
    for m in range(4):
        L.append("        %d => (%s)%s" % (m, ", ".join(c(D1[m][k]) for k in range(2)), "," if m < 3 else ""))
    L.append("    );")
    L.append("")
    L.append("end package buck_coeffs_pkg;")
    with open(chemin, "w", newline="\n") as f:
        f.write("\n".join(L) + "\n")


# ----------------------------------------------------------------------------
# 6) Programme principal
# ----------------------------------------------------------------------------
if __name__ == "__main__":
    Aj, Bj, Cj, Dj = charger_matrices()
    A, B, C1, D1 = quantifier(Aj, Bj, Cj, Dj)
    lignes, modes, ecart, diff_sw, val_max = derouler(A, B, C1, D1, Aj, Bj, Cj, Dj)

    ecrire_paquet(A, B, C1, D1, os.path.join(ICI, "buck_coeffs_pkg.vhd"))
    ecrire_vecteurs(lignes, os.path.join(ICI, "vecteurs_buck.txt"))

    nuls = sum(1 for bloc in (A, B, C1, D1) for v in np.array(bloc, dtype=object).flatten() if v == 0)
    total = sum(np.array(bloc, dtype=object).size for bloc in (A, B, C1, D1))
    print("Pas simules            : %d (%.2f ms)" % (len(lignes), len(lignes) * 200e-9 * 1e3))
    print("Coefficients           : %d au total, dont %d valent 0 apres arrondi" % (total, nuls))
    print("Pas par mode (0..3)    : %s" % modes)
    print("Valeurs max |x| (reel) : -iL %.3f A, vC %.3f V, ia %.3f A" % tuple(val_max))
    print("Ecart max entier/reel  : iL %.3e A, vC %.3e V, ia %.3e A" % tuple(ecart))
    print("Pas ou la diode differe: %d" % diff_sw)
    print("Fichiers ecrits        : buck_coeffs_pkg.vhd, vecteurs_buck.txt")
