"""Figures de validation et de budget temporel du rapport (GEI-1093).

Usage (depuis la racine du dépôt) :
  python docs/validation/tracer_validation.py
Entrées :
  ps_r5_controle/test_pc/journal_controleur.csv            (Simulink, pas de 50 µs)
  ps_r5_controle/r5/integration/essais/capture_uart_4_3blocs_synchronise.txt  (carte, pas de 50 µs)
  docs/validation/essai_couple_5-8_20261229_150422.csv      (carte, interface Python, 1 ms)
Sorties : docs/validation/validation_echelon_vitesse.pdf, validation_echelon_couple.pdf,
          docs/budget_temporel/budget_temporel.pdf
"""
import csv, os, sys
import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

R = sys.argv[1] if len(sys.argv) > 1 else "."
SIM = os.path.join(R, "ps_r5_controle/test_pc/journal_controleur.csv")
CARTE_V = os.path.join(R, "ps_r5_controle/r5/integration/essais/capture_uart_4_3blocs_synchronise.txt")
CARTE_C = os.path.join(R, "docs/validation/essai_couple_5-8_20261229_150422.csv")
SORTIE_V = os.path.join(R, "docs/validation")
SORTIE_B = os.path.join(R, "docs/budget_temporel")
TS = 50e-6

plt.rcParams.update({"font.family": "serif", "font.serif": ["Times New Roman", "TeX Gyre Termes", "DejaVu Serif"],
                     "font.size": 10, "axes.grid": True, "grid.color": "0.85", "grid.linewidth": 0.5,
                     "axes.spines.top": False, "axes.spines.right": False, "legend.frameon": False})

# Simulink : omega_ref, omega_L, omega_m, i_a, i_L_neg, d (une ligne par pas de 50 µs)
S = np.loadtxt(SIM, delimiter=",")
ts = np.arange(len(S)) * TS

# --- Échelon de vitesse : journal de la carte (essai 4) ---
lignes = open(CARTE_V, encoding="utf-8", errors="replace").read().splitlines()
debut = max(i for i, l in enumerate(lignes) if l == "DEBUT_DONNEES") + 2
fin = max(i for i, l in enumerate(lignes) if l == "FIN_DONNEES")
D = np.array([[int(v) for v in l.split(",")] for l in lignes[debut:fin] if len(l.split(",")) == 9], float)
tc = D[:, 0] * TS
wl_c, ia_c = D[:, 2] / 1e3, D[:, 4] / 1e3

fig, ax = plt.subplots(2, 1, figsize=(6.3, 4.6), sharex=True)
ax[0].plot(ts, S[:, 0], color="0.6", lw=0.8, ls=":", label=r"consigne $\omega_L^*$")
ax[0].plot(ts, S[:, 1], color="0.45", lw=1.2, ls="--", label="Simulink")
ax[0].plot(tc, wl_c, color="k", lw=0.9, label="carte")
ax[0].set_ylabel(r"$\omega_L$ [rad/s]"); ax[0].legend(loc="lower right")
ax[1].plot(ts, S[:, 3], color="0.45", lw=1.2, ls="--", label="Simulink")
ax[1].plot(tc, ia_c, color="k", lw=0.6, label="carte")
ax[1].set_ylabel(r"$i_a$ [A]"); ax[1].set_xlabel("temps [s]"); ax[1].legend(loc="upper right")
ax[1].set_xlim(0, 1.5)
fig.tight_layout(); fig.savefig(os.path.join(SORTIE_V, "validation_echelon_vitesse.pdf")); plt.close(fig)

# indicateurs
def t_atteint(t, w, seuil):
    i = np.argmax(w >= seuil); return t[i]
print("vitesse : t90 carte %.3f s, Simulink %.3f s" % (t_atteint(tc, wl_c, 90) - 0.05, t_atteint(ts, S[:, 1], 90) - 0.05))
m = tc <= 1.5
print("          max carte %.2f, Simulink %.2f" % (wl_c[m].max(), S[ts <= 1.5, 1].max()))
acc_c = (tc > 0.15) & (tc < 0.55); acc_s = (ts > 0.15) & (ts < 0.55)
print("          i_a accélération carte %.1f..%.1f, Simulink %.1f..%.1f" % (ia_c[acc_c].min(), ia_c[acc_c].max(), S[acc_s, 3].min(), S[acc_s, 3].max()))
reg_c = (tc > 1.2) & (tc < 1.5); reg_s = (ts > 1.2) & (ts < 1.5)
print("          régime i_a carte %.2f, Simulink %.2f ; w carte %.2f Simulink %.2f" % (ia_c[reg_c].mean(), S[reg_s, 3].mean(), wl_c[reg_c].mean(), S[reg_s, 1].mean()))
n = min(len(tc), int(1.5 / TS)); print("          écart RMS w 0-1,5 s : %.2f rad/s" % np.sqrt(np.mean((wl_c[:n] - S[:n, 1]) ** 2)))

# --- Échelon de couple : interface Python (carte) et Simulink, t = 0 à l'échelon ---
rows = list(csv.DictReader(open(CARTE_C)))
t = np.array([float(r["t_s"]) for r in rows]); tl = np.array([float(r["couple_resistif_N_m"]) for r in rows])
k = int(np.argmax(tl > tl[0])); t0 = t[k]
tcc = t - t0
wl_cc = np.array([float(r["omega_L_rad_s"]) for r in rows]); ia_cc = np.array([float(r["i_a_A"]) for r in rows])
ks = int(np.argmax(np.diff(np.r_[0, (ts >= 1.5)]) > 0)); tsc = ts - ts[ks]

fig, ax = plt.subplots(2, 1, figsize=(6.3, 4.6), sharex=True)
ax[0].plot(tsc, S[:, 1], color="0.45", lw=1.2, ls="--", label="Simulink")
ax[0].plot(tcc, wl_cc, color="k", lw=0.9, label="carte")
ax[0].set_ylabel(r"$\omega_L$ [rad/s]"); ax[0].legend(loc="lower right")
ax[1].plot(tsc, S[:, 3], color="0.45", lw=1.2, ls="--", label="Simulink")
ax[1].plot(tcc, ia_cc, color="k", lw=0.9, label="carte")
ax[1].set_ylabel(r"$i_a$ [A]"); ax[1].set_xlabel("temps depuis l'échelon de couple [s]"); ax[1].legend(loc="lower right")
ax[0].set_ylim(96, 101); ax[1].set_ylim(10, 35)
ax[1].set_xlim(-0.2, 1.0)
fig.tight_layout(); fig.savefig(os.path.join(SORTIE_V, "validation_echelon_couple.pdf")); plt.close(fig)

f_c = (tcc >= 0) & (tcc <= 1.0); f_s = (tsc >= 0) & (tsc <= 1.0)
print("couple : chute carte %.2f rad/s à %.3f s, Simulink %.2f rad/s à %.3f s" % (
    100 - wl_cc[f_c].min(), tcc[f_c][np.argmin(wl_cc[f_c])], 100 - S[f_s, 1].min(), tsc[f_s][np.argmin(S[f_s, 1])]))
av_c = (tcc > -0.5) & (tcc < 0); fi_c = (tcc > 0.8) & (tcc < 1.0); fi_s = (tsc > 0.8) & (tsc < 1.0)
print("         i_a avant %.2f ; à 0,8-1 s carte %.2f Simulink %.2f ; w à 0,8-1 s carte %.2f Simulink %.2f" % (
    ia_cc[av_c].mean(), ia_cc[fi_c].mean(), S[fi_s, 3].mean(), wl_cc[fi_c].mean(), S[fi_s, 1].mean()))
print("         pic i_a carte %.2f Simulink %.2f" % (ia_cc[f_c].max(), S[f_s, 3].max()))

# --- Budget temporel : part du pas occupée par le pire temps mesuré ---
unites = ["FPGA\n(pas de 200 ns)", "A53\n(pas de 10 µs)", "R5 cœur 0\n(pas de 50 µs)", "R5 cœur 1\n(période de 1 ms)"]
pire = [0.130, 3.20, 15.14, 9.73]          # µs
pas = [0.200, 10.0, 50.0, 1000.0]         # µs
part = [100 * p / q for p, q in zip(pire, pas)]
fig, ax = plt.subplots(figsize=(6.3, 2.4))
y = np.arange(len(unites))[::-1]
ax.barh(y, [100] * 4, color="0.92", edgecolor="0.6", lw=0.5)
ax.barh(y, part, color="0.35")
for yi, p, w, q in zip(y, part, pire, pas):
    ax.text(max(p, 2) + 1.5, yi, "%s µs / %s µs  (%.0f %%)" % (("%.2f" % w).replace(".", ","), ("%g" % q).replace(".", ","), p), va="center", fontsize=9)
ax.set_yticks(y); ax.set_yticklabels(unites); ax.set_xlim(0, 100); ax.set_xlabel("part du pas occupée par le pire temps mesuré [%]")
ax.grid(axis="y", visible=False)
fig.tight_layout(); fig.savefig(os.path.join(SORTIE_B, "budget_temporel.pdf")); plt.close(fig)
