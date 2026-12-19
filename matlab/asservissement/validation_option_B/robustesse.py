"""Validation préliminaire de l'option B (amortissement actif) — voir README_option_B.md."""
import numpy as np, modele
from importlib import reload
def verifier(Kp,Ki,Ka,facteurs):
    out=[]
    for fL,fLb,fC in facteurs:
        modele.L, modele.Lb, modele.Cb = 420e-6*fL, 1e-4*fLb, 3e-3*fC
        modele.A[:]=np.array([[0,-1/modele.Lb,0],[1/modele.Cb,0,-1/modele.Cb],[0,1/modele.L,-modele.R/modele.L]])
        modele.B[:]=np.array([[1/modele.Lb,0],[0,0],[0,-1/modele.L]])
        import analyse; reload(analyse)
        rho,z,_=analyse.evaluer(Kp,Ki,Ka); out.append((fL,fLb,fC,round(rho,4),round(z,2)))
    return out
F=[(a,b,c) for a in (0.7,1,1.3) for b in (0.7,1,1.3) for c in (0.7,1,1.3)]
r=verifier(0.28,40,0.30,F)
print("pire rayon",max(x[3] for x in r),"pire zeta",min(x[4] for x in r))
for x in r:
    if x[4]<0.4 or x[3]>=1: print(x)
