"""Analyse de l'essai du système intégré (sortie UART de main_integration.c).

Utilisation : python analyse_integration.py capture_uart_integration.txt [journal_controleur.csv]
  - lit le dernier essai du fichier (entre DEBUT_DONNEES et FIN_DONNEES)
  - si le journal Simulink est donné (ps_r5_controle/test_pc/journal_controleur.csv), le superpose
  - crée la figure à côté de la capture, avec le même nom : capture_uart_XXX.txt -> figure_XXX.png
    (chaque essai garde sa figure ; rien n'est écrasé)
"""
import os
import sys
import numpy as np
import matplotlib.pyplot as plt

TS = 50e-6
NS_PAR_CYCLE = 2.0

lignes = open(sys.argv[1], encoding="utf-8", errors="replace").read().splitlines()
debut = max(i for i, l in enumerate(lignes) if l == "DEBUT_DONNEES") + 2
fin = max(i for i, l in enumerate(lignes) if l == "FIN_DONNEES")
brutes = [l.split(",") for l in lignes[debut:fin]]
valides = [b for b in brutes if len(b) == 9]
if len(valides) != len(brutes):
    print("%d ligne(s) incomplète(s) ignorée(s) (caractères perdus sur l'UART)" % (len(brutes) - len(valides)))
D = np.array([[int(v) for v in b] for b in valides], dtype=float)

t = D[:, 0] * TS
consigne, omega_L, omega_m = D[:, 1] / 1e3, D[:, 2] / 1e3, D[:, 3] / 1e3
i_a, i_Lb = D[:, 4] / 1e3, -D[:, 5] / 1e3
d = D[:, 6] / 1e6
duree_us = D[:, 7] * NS_PAR_CYCLE / 1000.0
periode_us = D[1:, 8] * NS_PAR_CYCLE / 1000.0

print("%d pas de commande (%.2f s)" % (len(D), len(D) * TS))
print("omega_L final : %.2f rad/s (consigne %.1f)" % (omega_L[-1], consigne[-1]))
print("controle_pas() : moyenne %.3f us, max %.3f us" % (duree_us.mean(), duree_us.max()))
print("période de commande : min %.3f us, max %.3f us (attendu 50 us)" % (periode_us.min(), periode_us.max()))

sim = None
if len(sys.argv) > 2:
    S = np.loadtxt(sys.argv[2], delimiter=",")       # wL_ref, wL, wm, ia, iL_neg, d
    n = min(len(S), len(D))
    sim = (np.arange(n) * TS, S[:n])

fig, ax = plt.subplots(4, 1, sharex=True, figsize=(10, 11))
ax[0].plot(t, consigne, "k:", label="consigne")
ax[0].plot(t, omega_L, label="ω_L carte")
if sim: ax[0].plot(sim[0], sim[1][:, 1], "--", label="ω_L Simulink")
ax[0].set_ylabel("vitesse [rad/s]")
ax[1].plot(t, i_a, label="i_a carte")
if sim: ax[1].plot(sim[0], sim[1][:, 3], "--", label="i_a Simulink")
ax[1].set_ylabel("i_a [A]")
ax[2].plot(t, i_Lb, label="i_Lb carte")
if sim: ax[2].plot(sim[0], -sim[1][:, 4], "--", label="i_Lb Simulink")
ax[2].set_ylabel("i_Lb [A]")
ax[3].plot(t, d, label="d carte")
ax[3].set_ylabel("rapport cyclique d")
ax[3].set_xlabel("temps [s]")
for a in ax:
    a.grid(True)
    a.legend(loc="lower right")
fig.suptitle("Système intégré : FPGA (buck) + A53 (mécanique) + R5 (commande)")
fig.tight_layout()
nom = os.path.splitext(os.path.basename(sys.argv[1]))[0]
if nom.startswith("capture_uart_"):
    nom = nom[len("capture_uart_"):]
sortie = os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), "figure_" + nom + ".png")
fig.savefig(sortie, dpi=150)
print("figure : " + sortie)
