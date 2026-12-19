"""Analyse de l'essai de temps réel du R5 (sortie UART de main.c).

Utilisation : python analyse_temps.py capture_uart.txt
  - capture_uart.txt : tout ce que la carte a envoyé sur l'UART (journal du terminal série)
  - crée temps_execution_r5.png et affiche les statistiques
"""
import sys
import numpy as np
import matplotlib.pyplot as plt

NS_PAR_CYCLE = 2.0          # R5 à 500 MHz

lignes = open(sys.argv[1], encoding="utf-8", errors="replace").read().splitlines()
debut = max(i for i, l in enumerate(lignes) if l == "DEBUT_DONNEES") + 2   # dernier essai du fichier ; saute le marqueur et l en-tête
fin = max(i for i, l in enumerate(lignes) if l == "FIN_DONNEES")
donnees = np.array([[int(v) for v in l.split(",")] for l in lignes[debut:fin]])

duree_us = donnees[:, 1] * NS_PAR_CYCLE / 1000.0
periode_us = donnees[1:, 2] * NS_PAR_CYCLE / 1000.0   # le premier pas n'a pas de période

print("%d pas" % len(donnees))
print("controle_pas() : min %.3f us, moyenne %.3f us, max %.3f us" % (duree_us.min(), duree_us.mean(), duree_us.max()))
print("période        : min %.3f us, moyenne %.3f us, max %.3f us (attendu 50 us)"
      % (periode_us.min(), periode_us.mean(), periode_us.max()))
print("charge du processeur : moyenne %.2f %%, pire cas hors 1er pas %.2f %% (1er pas, cache froid : %.2f %%)"
      % (100.0 * duree_us.mean() / 50.0, 100.0 * duree_us[1:].max() / 50.0, 100.0 * duree_us[0] / 50.0))

fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(11, 4))
ax1.hist(duree_us, bins=50)
ax1.set_xlabel("durée de controle_pas() [µs]")
ax1.set_ylabel("nombre de pas")
ax1.set_title("Temps d'exécution sur le R5 (500 MHz)")
ax1.grid(True)
ax2.hist(periode_us, bins=50)
ax2.set_xlabel("période entre deux interruptions [µs]")
ax2.set_title("Période de la boucle (consigne 50 µs)")
ax2.grid(True)
fig.tight_layout()
fig.savefig("temps_execution_r5.png", dpi=150)
