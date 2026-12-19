"""Validation préliminaire de l'option B (amortissement actif) — voir README_option_B.md."""
import numpy as np
from modele import discretiser, Vdc
Ts = 50e-6
Ad, Bd = discretiser(Ts)
Bv = Bd[:, :1]

def boucle_fermee(Kp, Ki, Ka):
    """Système linéaire bouclé (sans saturation). États : x(3), I (intégrale du PI), u_prec (commande retardée).
    Mesures prises à k, commande calculée à k et appliquée à k+1 (retard d'un pas)."""
    # commande calculée : v = Kp*(r - ia) + I - Ka*(iLb - ia)
    # x[k+1] = Ad x + Bv*u_prec ; I[k+1] = I + Ki*Ts*(r - ia) ; u_prec[k+1] = v
    n = 5
    M = np.zeros((n, n)); Nr = np.zeros((n, 1))
    M[:3, :3] = Ad; M[:3, 4:5] = Bv
    M[3, 3] = 1; M[3, 2] = -Ki*Ts; Nr[3, 0] = Ki*Ts
    M[4, 0] = -Ka; M[4, 2] = -Kp + Ka; M[4, 3] = 1; Nr[4, 0] = Kp
    return M, Nr

def evaluer(Kp, Ki, Ka):
    M, _ = boucle_fermee(Kp, Ki, Ka)
    ev = np.linalg.eigvals(M)
    rho = max(abs(ev))
    # amortissement minimal des pôles complexes (via équivalent continu)
    s = np.log(ev.astype(complex)) / Ts
    cplx = s[abs(s.imag) > 1]
    zeta = min((-c.real / abs(c)) for c in cplx) if len(cplx) else 1.0
    return rho, zeta, s

if __name__ == "__main__":
    for Kp, Ki, Ka in [(0.1, 1.35, 0), (2.178e-6, 0.0871, 0)]:
        rho, z, _ = evaluer(Kp, Ki, Ka)
        print(f"Kp={Kp} Ki={Ki} Ka={Ka}: rayon={rho:.5f} zeta_min={z:.4f}")
    # recherche : amortissement minimal >= 0.5 et pôle dominant le plus rapide
    best = []
    for Ka in np.linspace(0, 3, 61):
        for Kp in np.linspace(0, 1.0, 51):
            for Ki in [1, 3, 10, 30, 60, 100, 200, 400]:
                rho, z, s = evaluer(Kp, Ki, Ka)
                if rho < 1 and z >= 0.5:
                    lent = min(abs(c.real) for c in s if abs(c) > 1e-9)  # pôle le plus lent (rad/s)
                    best.append((lent, Ka, Kp, Ki, z))
    best.sort(reverse=True)
    for b in best[:10]: print("pôle le plus lent %.0f rad/s (tau=%.2f ms)  Ka=%.2f Kp=%.2f Ki=%g zeta=%.2f" % (b[0], 1e3/b[0], *b[1:]))
