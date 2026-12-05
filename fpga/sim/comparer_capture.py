r"""
comparer_capture.py  -  Projet GEI1093, point 1.1 sur carte

Compare, pas par pas et au bit pres, une capture ILA de la carte (fichier CSV
ecrit par write_hw_ila_data) avec le modele en entiers modele_bit_a_bit.py.

Principe :
  1) on lit le CSV et on ne garde que les echantillons ou pret = 1
     (un par pas de 200 ns) ; l'echantillon du declenchement (pret = 0) est ecarte ;
  2) on prend l'etat du PREMIER pas capture comme point de depart ;
  3) pour chaque pas suivant, on calcule le nouvel etat avec pas_entier(),
     en donnant au modele le meme gw que celui capture sur la carte
     et la valeur de e reglee dans la VIO (constante pendant l'essai) ;
  4) on compare les 48 bits de -iL, vC, ia et l'etat de la diode.

Utilisation :  python comparer_capture.py captures\essai18_r0_vers_r125.csv 0
               (le dernier nombre est e en volts, tel que regle dans la VIO)
"""
import csv
import sys
import modele_bit_a_bit as m

# ---------------------------------------------------------------- 1) lecture
chemin = sys.argv[1]
e_volts = float(sys.argv[2]) if len(sys.argv) > 2 else 0.0

with open(chemin, newline="") as f:
    lignes = list(csv.reader(f))
entete = lignes[0]
donnees = lignes[2:]                       # ligne 2 = "Radix - ...", on la saute

def colonne(nom):
    """Numero de la colonne dont le nom se termine par _<nom> ou _<nom>[..]."""
    for i, n in enumerate(entete):
        if n.split("[")[0].endswith("_" + nom):
            return i
    raise KeyError(nom)

c = {k: colonne(k) for k in ("x_il_neg", "x_vc", "x_ia", "rapport", "sw_diode", "gw", "pret")}
pas = [d for d in donnees if int(d[c["pret"]], 16) == 1]      # un echantillon par pas
print("Echantillons dans le fichier : %d ; pas (pret = 1) : %d" % (len(donnees), len(pas)))

def etat(d):
    return [int(d[c["x_il_neg"]]), int(d[c["x_vc"]]), int(d[c["x_ia"]])]

# ------------------------------------------------- 2) modele et point de depart
Aj, Bj, Cj, Dj = m.charger_matrices()
A, B, C1, D1 = m.quantifier(Aj, Bj, Cj, Dj)
vs_i = m.vers_entier(m.VS_REEL)
e_i = m.vers_entier(e_volts)
seuil_i = m.vers_entier(m.SEUIL_REEL)

x = etat(pas[0])
sw = int(pas[0][c["sw_diode"]], 16)
print("Depart (pas 0 de la capture) : -iL, vC, ia =", x, " diode =", sw)

# ------------------------------------------------- 3) et 4) rejeu et comparaison
differents = []
for k in range(1, len(pas)):
    gw = int(pas[k][c["gw"]], 16)
    x, sw = m.pas_entier(x, [vs_i, e_i], gw, sw, A, B, C1, D1, seuil_i)
    carte = etat(pas[k])
    sw_carte = int(pas[k][c["sw_diode"]], 16)
    if carte != x or sw_carte != sw:
        differents.append(k)
        x, sw = carte, sw_carte            # on se recale pour continuer a compter

print("Pas compares : %d ; pas differents au bit pres : %d" % (len(pas) - 1, len(differents)))
if differents:
    print("Premiers pas differents :", differents[:10])

# ------------------------------------------------- resume physique
U = 2.0 ** 32
il = [-int(d[c["x_il_neg"]]) / U for d in pas]
vc = [int(d[c["x_vc"]]) / U for d in pas]
ia = [int(d[c["x_ia"]]) / U for d in pas]
print("Duree capturee : %.1f us" % ((len(pas) - 1) * 0.2))
print("Valeurs finales : iL = %.3f A, vC = %.3f V, ia = %.3f A" % (il[-1], vc[-1], ia[-1]))
print("RESULTAT :", "IDENTIQUE AU BIT PRES" if not differents else "DIFFERENCES TROUVEES")
