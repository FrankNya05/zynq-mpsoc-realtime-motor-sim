"""Analyse du test unitaire sur la carte : rejeu du journal Simulink par le R5 (main.c, ESSAI_REJEU = 1).

Utilisation : python analyse_rejeu.py capture_uart_rejeu.txt
  - lit le dernier essai du fichier (entre DEBUT_DONNEES et FIN_DONNEES)
  - crée rejeu_r5_simulink.png : d calculé par le R5 et par Simulink, leur écart, et les temps mesurés
"""
import sys
import numpy as np
import matplotlib.pyplot as plt

NS_PAR_CYCLE = 2.0        # R5 à 500 MHz
TS = 50e-6                # un pas = 50 us

lignes = open(sys.argv[1], encoding="utf-8", errors="replace").read().splitlines()
debut = max(i for i, l in enumerate(lignes) if l == "DEBUT_DONNEES") + 2
fin = max(i for i, l in enumerate(lignes) if l == "FIN_DONNEES")
D = np.array([[int(v) for v in l.split(",")] for l in lignes[debut:fin]])

t = D[:, 0] * TS
duree_us = D[:, 1] * NS_PAR_CYCLE / 1000.0
periode_us = D[1:, 2] * NS_PAR_CYCLE / 1000.0
d_r5 = D[:, 3] / 1e6
d_sim = D[:, 4] / 1e6
ecart = d_r5 - d_sim

print("%d pas rejoués (%.2f s)" % (len(D), len(D) * TS))
print("écart |d_R5 - d_Simulink| : max %.2e (soit %.3f pas du registre 0..250)" % (np.abs(ecart).max(), 250 * np.abs(ecart).max()))
k0 = np.argmax(np.abs(ecart) > 1e-5) if (np.abs(ecart) > 1e-5).any() else None
if k0 is not None:
    print("premier écart > 1e-5 au pas %d (t = %.4f s)" % (k0, k0 * TS))
print("controle_pas() : moyenne %.3f us, max %.3f us (max hors 1er pas : %.3f us)"
      % (duree_us.mean(), duree_us.max(), duree_us[1:].max()))
print("période        : min %.3f us, max %.3f us (attendu 50 us)" % (periode_us.min(), periode_us.max()))

fig, ax = plt.subplots(3, 1, figsize=(10, 9))
ax[0].plot(t, d_sim, label="Simulink (Controleur_R5)", linewidth=2)
ax[0].plot(t, d_r5, "--", label="R5 sur la carte", linewidth=1.2)
ax[0].set_ylabel("rapport cyclique d")
ax[0].set_xlabel("temps simulé [s]")
ax[0].legend()
ax[0].grid(True)
ax[1].plot(t, 250 * ecart, linewidth=1)
ax[1].set_ylabel("écart d_R5 − d_Simulink\n[pas du registre 0..250]")
ax[1].set_xlabel("temps simulé [s]")
ax[1].grid(True)
ax[2].hist(duree_us, bins=60)
ax[2].set_xlabel("durée de controle_pas() sur le R5 [µs]")
ax[2].set_ylabel("nombre de pas")
ax[2].grid(True)
fig.suptitle("Test unitaire sur la carte : rejeu du journal Simulink par le R5")
fig.tight_layout()
fig.savefig("rejeu_r5_simulink.png", dpi=150)
