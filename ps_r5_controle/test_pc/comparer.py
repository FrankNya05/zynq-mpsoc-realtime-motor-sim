"""Superpose le d calculé par Simulink et par le code C, et trace leur écart.
Utilisation : python comparer.py resultat_c.csv [figure.png]  (par défaut comparaison_simulink_c.png)"""
import sys
import numpy as np
import matplotlib.pyplot as plt

donnees = np.genfromtxt(sys.argv[1], delimiter=",", names=True)
t, d_sim, d_c = donnees["t"], donnees["d_simulink"], donnees["d_c"]

fig, (ax1, ax2) = plt.subplots(2, 1, sharex=True, figsize=(9, 6))
ax1.plot(t, d_sim, label="Simulink (Controleur_R5)", linewidth=2)
ax1.plot(t, d_c, "--", label="Code C (controle_pas)", linewidth=1.2)
ax1.set_ylabel("rapport cyclique d")
ax1.legend()
ax1.grid(True)
ax2.plot(t, (d_c - d_sim) * 250, linewidth=1)
ax2.set_ylabel("écart (pas du registre 0..250)")
ax2.set_xlabel("temps [s]")
ax2.grid(True)
fig.suptitle("Validation du contrôleur C contre Simulink (entrées rejouées)")
fig.tight_layout()
sortie = sys.argv[2] if len(sys.argv) > 2 else "comparaison_simulink_c.png"
fig.savefig(sortie, dpi=150)
print("Écart maximal : %.3g (%.3g pas du registre)" % (np.max(np.abs(d_c - d_sim)), 250 * np.max(np.abs(d_c - d_sim))))
