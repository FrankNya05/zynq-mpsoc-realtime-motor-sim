"""Comparaison temporelle option A (PI seul) / option B (PI + amortissement actif) sur le modèle moyen.
Boucle de courant à Ts = 50 µs, commande appliquée au pas suivant, saturation de d dans [0, 1],
intégrateur gelé pendant la saturation et borné à 0 (exigence de l'énoncé)."""
import numpy as np
import matplotlib; matplotlib.use("Agg")
import matplotlib.pyplot as plt
from modele import discretiser, Vdc, R

Ts = 50e-6
Ad, Bd = discretiser(Ts)
E_REGIME = 30.0                      # f.c.é.m. à 100 rad/s [V]
I0 = 5 / 0.3                         # courant de régime [A]
V0 = E_REGIME + R * I0               # tension de régime [V]

def simuler(Kp, Ki, Ka, t_fin, t_echelon=5e-3, i_final=I0 + 5):
    n = int(t_fin / Ts)
    x = np.array([I0, V0, I0])       # départ au point de fonctionnement
    integ, u_appl = V0, V0
    hist = np.zeros((n, 4))
    for k in range(n):
        t = k * Ts
        i_ref = i_final if t >= t_echelon else I0
        iLb, vC, ia = x
        err = i_ref - ia
        v = Kp * err + integ - Ka * (iLb - ia)
        d = min(max(v / Vdc, 0.0), 1.0)
        sature = (v / Vdc > 1.0) or (v / Vdc < 0.0)
        if not sature:
            integ = max(integ + Ki * Ts * err, 0.0)
        x = Ad @ x + Bd @ np.array([u_appl, E_REGIME])
        u_appl = d * Vdc             # appliquée au pas suivant (retard d'un pas)
        hist[k] = (t, i_ref, ia, d)
    return hist

if __name__ == "__main__":
    reglages = [("A : PI seul (Kp≈0, Ki=0,087)", (2.178e-6, 0.0871, 0.0), "#D85A30"),
                ("B1 : Ka=0,30  Kp=0,26  Ki=10", (0.26, 10.0, 0.30), "#534AB7"),
                ("B2 : Ka=0,30  Kp=0,28  Ki=40", (0.28, 40.0, 0.30), "#0F6E56")]
    H = [simuler(*g, 0.8) for _, g, _ in reglages]
    np.savetxt("comparaison_A_B.dat", np.column_stack([H[0][:, 0], H[0][:, 1]] + [h[:, 2] for h in H] + [h[:, 3] for h in H]),
               header="t i_ref ia_A ia_B1 ia_B2 d_A d_B1 d_B2", comments="", fmt="%.6g")
    fig, ax = plt.subplots(2, 2, figsize=(11, 6.5), sharex="col")
    for col, (tmax, titre) in enumerate([(0.8, "Vue d'ensemble (0 à 0,8 s)"), (0.03, "Zoom sur l'échelon (0 à 30 ms)")]):
        m = H[0][:, 0] <= tmax
        ax[0, col].plot(H[0][m, 0]*1e3, H[0][m, 1], "k--", lw=1, label="consigne $i_a^*$")
        for (nom, _, c), h in zip(reglages, H):
            ax[0, col].plot(h[m, 0]*1e3, h[m, 2], color=c, lw=1.3, label=nom)
            ax[1, col].plot(h[m, 0]*1e3, h[m, 3], color=c, lw=1.1)
        ax[0, col].set_title(titre); ax[1, col].set_xlabel("temps (ms)")
        for a in ax[:, col]: a.grid(alpha=0.3)
    ax[0, 0].set_ylabel("courant $i_a$ (A)"); ax[1, 0].set_ylabel("rapport cyclique $d$")
    ax[0, 0].legend(loc="lower right", fontsize=8.5)
    fig.suptitle("Boucle de courant sur le modèle moyen : échelon de consigne de 16,7 A à 21,7 A ($T_s$ = 50 µs)")
    fig.tight_layout(); fig.savefig("comparaison_A_B.png", dpi=150)
    def t_reponse(h, tol=0.05):
        err = abs(h[:, 2]-h[:, 1]); idx = np.where((err > tol*5) & (h[:, 0] > 5e-3))[0]
        return (h[idx[-1], 0]-5e-3)*1e3 if len(idx) else 0
    for (nom, _, _), h in zip(reglages, H):
        print(nom, ": établissement à 5 %% en %.1f ms, dépassement %.1f %%" % (t_reponse(h), 100*(h[:, 2].max()-h[-1, 1])/5))
