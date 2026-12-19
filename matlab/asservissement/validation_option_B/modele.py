"""Modèle moyen buck + induit, discrétisé exactement (bloqueur d'ordre 0) au pas de la boucle de courant.
États x = [iLb, vC, ia] ; entrées u = [v_moy, e]."""
import numpy as np
from scipy.linalg import expm
R, L, Lb, Cb, Vdc = 0.00908, 420e-6, 1e-4, 3e-3, 100.0
A = np.array([[0, -1/Lb, 0],
              [1/Cb, 0, -1/Cb],
              [0, 1/L, -R/L]])
B = np.array([[1/Lb, 0],
              [0, 0],
              [0, -1/L]])
def discretiser(Ts):
    M = np.zeros((5, 5)); M[:3, :3] = A; M[:3, 3:] = B
    E = expm(M * Ts)
    return E[:3, :3], E[:3, 3:]
