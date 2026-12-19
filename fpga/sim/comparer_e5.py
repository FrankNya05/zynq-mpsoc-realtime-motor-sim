"""
comparer_e5.py - Projet GEI1093
Compare au bit pres les captures de l'essai E5 de test_axi.c (ia et -iL lus par
l'A53 dans IA et IL, a k pas de 10 us apres l'application de RAPPORT = 125)
au modele en entiers modele_bit_a_bit.py (depart de l'etat nul, e = 0).
Utilisation : python comparer_e5.py   (meme dossier que modele_bit_a_bit.py)
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import modele_bit_a_bit as M

Aj, Bj, Cj, Dj = M.charger_matrices()
A, B, C1, D1 = M.quantifier(Aj, Bj, Cj, Dj)
vs, seuil, e = M.vers_entier(M.VS_REEL), M.vers_entier(M.SEUIL_REEL), 0

def s64(haut, bas):
    v = (haut << 32) | bas
    return v - (1 << 64) if v >> 63 else v

# Captures E5 (terminal du 19-12-2026) : k -> (IA haut, IA bas, IL haut, IL bas)
carte = {
    1:  (0x00000000, 0x0008A9DA, 0xFFFFFFF6, 0x0045281A),
    2:  (0x00000000, 0x004552A6, 0xFFFFFFEC, 0x01A63E62),
    5:  (0x00000000, 0x03B32DEE, 0xFFFFFFE7, 0x11F11659),
    10: (0x00000000, 0x173478FF, 0xFFFFFFCE, 0x697D2DC9),
    40: (0x00000004, 0x74CAC95B, 0xFFFFFF4B, 0x29C67B41),
    80: (0x0000001E, 0xBAB3C778, 0xFFFFFEF3, 0x07014C74),
}

for idle in (0, 250, 2500):          # pas au repos avant l'echelon (etat diode)
    x, sw = [0, 0, 0], 0
    for _ in range(idle):
        x, sw = M.pas_entier(x, [vs, e], 0, sw, A, B, C1, D1, seuil)
    assert x == [0, 0, 0]
    sw_depart = sw
    res = {}
    n = 0
    for k in range(1, 81):
        for _ in range(50):
            gw = 1 if (n % 250) < 125 else 0
            x, sw = M.pas_entier(x, [vs, e], gw, sw, A, B, C1, D1, seuil)
            n += 1
        if k in carte:
            res[k] = (x[2], x[0])
    print(f"--- repos avant echelon : {idle} pas (diode au depart = {sw_depart})")
    ok = 0
    for k, (iah, ial, ilh, ill) in carte.items():
        ia_c, il_c = s64(iah, ial), s64(ilh, ill)
        ia_m, il_m = res[k]
        egal = (ia_c == ia_m) and (il_c == il_m)
        ok += egal
        print(f"k={k:3d}  ia carte {M.vers_reel(ia_c):12.6f} modele {M.vers_reel(ia_m):12.6f}  d={ia_c-ia_m:+d} | "
              f"-iL carte {M.vers_reel(il_c):12.6f} modele {M.vers_reel(il_m):12.6f}  d={il_c-il_m:+d}  {'IDENTIQUE' if egal else 'DIFFERENT'}")
    print(f"=> {ok}/6 captures identiques au bit pres")
