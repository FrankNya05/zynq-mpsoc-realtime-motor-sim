"""Convertit le journal Simulink (test_pc/journal_controleur.csv) en fichier C pour le R5.

Utilisation (depuis ps_r5_controle/r5/) : python generer_journal_c.py
Crée journal_simulink.c et journal_simulink.h (générés, non versionnés).
Colonnes du CSV : wL_ref, wL, wm, ia, iL_neg, d calculé par Controleur_R5.
"""
import os

ici = os.path.dirname(os.path.abspath(__file__))
source = os.path.join(ici, "..", "test_pc", "journal_controleur.csv")

lignes = [l.strip() for l in open(source, encoding="utf-8") if l.strip()]
valeurs = [[float(v) for v in l.split(",")] for l in lignes]
n = len(valeurs)


def litteral_float(x):
    """Écrit x comme constante float du C (ex. 0 -> 0.0f, 1e-3 -> 0.001f)."""
    t = "%.17g" % x
    if not any(ch in t for ch in ".eE"):
        t += ".0"
    return t + "f"


with open(os.path.join(ici, "journal_simulink.h"), "w", encoding="utf-8") as h:
    h.write("/* Généré par generer_journal_c.py à partir de test_pc/journal_controleur.csv : ne pas modifier. */\n")
    h.write("#ifndef JOURNAL_SIMULINK_H\n#define JOURNAL_SIMULINK_H\n\n")
    h.write("#define N_JOURNAL %dU   /* nombre de pas enregistrés (un toutes les 50 us) */\n\n" % n)
    h.write("/* Entrées de Controleur_R5 à chaque pas : wL_ref, wL, wm, ia, iL_neg */\n")
    h.write("extern const float journal_entrees[N_JOURNAL][5];\n")
    h.write("/* Rapport cyclique calculé par Simulink au même pas */\n")
    h.write("extern const float journal_d_simulink[N_JOURNAL];\n\n#endif\n")

with open(os.path.join(ici, "journal_simulink.c"), "w", encoding="utf-8") as c:
    c.write("/* Généré par generer_journal_c.py à partir de test_pc/journal_controleur.csv : ne pas modifier. */\n")
    c.write('#include "journal_simulink.h"\n\n')
    c.write("const float journal_entrees[N_JOURNAL][5] = {\n")
    for v in valeurs:
        c.write("    {%s},\n" % ", ".join(litteral_float(x) for x in v[:5]))
    c.write("};\n\nconst float journal_d_simulink[N_JOURNAL] = {\n")
    for v in valeurs:
        c.write("    %s,\n" % litteral_float(v[5]))
    c.write("};\n")

print("%d pas écrits dans journal_simulink.c / journal_simulink.h" % n)
