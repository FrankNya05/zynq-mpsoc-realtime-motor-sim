"""Calcul des performances d'un essai échelon (module gui).

Fonctions sans interface graphique, utilisées à la fin d'un « essai échelon » :
elles reçoivent les échantillons enregistrés pendant l'essai et l'instant de l'échelon,
et renvoient les grandeurs à comparer avec Simulink dans le rapport.

Définitions retenues (à rappeler dans le rapport) :
- valeur finale       : moyenne de ω_L sur les 10 % derniers échantillons de l'essai ;
- temps de réponse 5 %: temps, compté depuis l'échelon, après lequel ω_L reste à ±5 % de la
                        variation totale autour de la valeur finale ;
- dépassement         : plus grand écart au-delà de la valeur finale, en % de la variation ;
- erreur statique     : consigne − valeur finale ;
- échelon de couple   : chute maximale de ω_L et temps de rétablissement à ±2 % de la consigne.
"""

from dataclasses import dataclass, field

DUREE_REFERENCE_AVANT_S = 0.2   # moyenne avant l'échelon sur cette durée
FRACTION_FINALE = 0.10          # moyenne finale sur les 10 % derniers échantillons
TOLERANCE_REPONSE = 0.05        # bande du temps de réponse : ±5 % de la variation
TOLERANCE_RETABLISSEMENT = 0.02  # échelon de couple : retour à ±2 % de la consigne


@dataclass
class Resultat:
    """Résultat d'un essai : lignes (nom, valeur, unité) prêtes à afficher."""
    titre: str
    lignes: list = field(default_factory=list)
    remarques: list = field(default_factory=list)

    def ajouter(self, nom: str, valeur, unite: str = "", format_: str = "{:.3f}") -> None:
        # « + 0.0 » évite l'affichage de « -0.000 » pour un zéro négatif
        texte = "non atteint" if valeur is None else format_.format(valeur + 0.0)
        self.lignes.append((nom, texte, unite))

    def en_texte(self) -> str:
        largeur = max(len(n) for n, _, _ in self.lignes) if self.lignes else 0
        sortie = [self.titre, "=" * len(self.titre)]
        sortie += [f"{n:<{largeur}} : {v} {u}".rstrip() for n, v, u in self.lignes]
        if self.remarques:
            sortie.append("")
            sortie += [f"Remarque : {r}" for r in self.remarques]
        return "\n".join(sortie)


def _moyenne(valeurs):
    return sum(valeurs) / len(valeurs) if valeurs else float("nan")


def _decouper(t, y, t_echelon):
    """Sépare l'essai en « avant l'échelon » (fenêtre de référence) et « après »."""
    avant = [v for ti, v in zip(t, y) if t_echelon - DUREE_REFERENCE_AVANT_S <= ti < t_echelon]
    apres_t = [ti for ti in t if ti >= t_echelon]
    apres_y = [v for ti, v in zip(t, y) if ti >= t_echelon]
    return avant, apres_t, apres_y


def _valeur_finale(apres_y):
    n = max(1, int(len(apres_y) * FRACTION_FINALE))
    return _moyenne(apres_y[-n:])


def _encore_en_mouvement(apres_y, variation):
    """Vrai si le signal évolue encore sur les 10 % finaux (régime établi non atteint).

    Compare les moyennes des deux moitiés de cette fenêtre finale : un écart de plus
    de 1 % de la variation totale signifie que la « valeur finale » n'est pas stable.
    """
    n = max(2, int(len(apres_y) * FRACTION_FINALE))
    fin = apres_y[-n:]
    return abs(_moyenne(fin[n // 2:]) - _moyenne(fin[:n // 2])) > 0.01 * abs(variation)


def _temps_hors_bande(apres_t, apres_y, centre, demi_largeur, t_echelon):
    """Temps (depuis l'échelon) du dernier échantillon hors de la bande centre ± demi_largeur.

    Renvoie 0 si le signal n'en sort jamais, None s'il est encore hors bande à la fin
    de l'essai (régime établi non atteint : allonger l'essai).
    """
    dernier = None
    for i, (ti, v) in enumerate(zip(apres_t, apres_y)):
        if abs(v - centre) > demi_largeur:
            dernier = i
    if dernier is None:
        return 0.0
    if dernier == len(apres_t) - 1:
        return None
    return apres_t[dernier + 1] - t_echelon


def analyser_echelon_vitesse(t, omega_L, i_a, t_echelon, consigne_finale):
    """Échelon de consigne de vitesse : réponse de ω_L (vitesses en rad/s)."""
    avant, apres_t, apres_w = _decouper(t, omega_L, t_echelon)
    r = Resultat("Essai : échelon de vitesse")
    if not avant or len(apres_w) < 10:
        r.remarques.append("pas assez d'échantillons avant ou après l'échelon")
        return r

    w0 = _moyenne(avant)
    w_fin = _valeur_finale(apres_w)
    variation = w_fin - w0
    r.ajouter("ω_L avant l'échelon", w0, "rad/s")
    r.ajouter("ω_L finale", w_fin, "rad/s")
    r.ajouter("Consigne finale", consigne_finale, "rad/s")
    if abs(variation) < 1e-6:
        r.remarques.append("ω_L n'a pas varié : vérifier que l'échelon a été reçu par la carte")
        return r

    # Dépassement : ce qui va au-delà de la valeur finale, dans le sens de la variation
    if variation > 0:
        extreme = max(apres_w)
        depassement = max(0.0, (extreme - w_fin) / variation * 100.0)
    else:
        extreme = min(apres_w)
        depassement = max(0.0, (w_fin - extreme) / -variation * 100.0)

    t_rep = _temps_hors_bande(apres_t, apres_w, w_fin, TOLERANCE_REPONSE * abs(variation), t_echelon)
    erreur = consigne_finale - w_fin

    r.ajouter("Temps de réponse à 5 %", t_rep, "s", "{:.4f}")
    r.ajouter("Dépassement", depassement, "%", "{:.2f}")
    r.ajouter("Valeur maximale de ω_L" if variation > 0 else "Valeur minimale de ω_L", extreme, "rad/s")
    r.ajouter("Erreur statique", erreur, "rad/s", "{:.4f}")
    if consigne_finale:
        r.ajouter("Erreur statique relative", erreur / consigne_finale * 100.0, "%", "{:.3f}")

    _, _, apres_i = _decouper(t, i_a, t_echelon)
    r.ajouter("Pic de i_a après l'échelon", max(apres_i, key=abs), "A", "{:.2f}")
    r.ajouter("i_a finale", _valeur_finale(apres_i), "A", "{:.2f}")
    if t_rep is None:
        r.remarques.append("ω_L n'est pas restée dans la bande de 5 % avant la fin : allonger l'essai")
    if _encore_en_mouvement(apres_w, variation):
        r.remarques.append("ω_L évolue encore à la fin de l'essai : régime établi non atteint, "
                           "les valeurs ci-dessus ne sont pas fiables (allonger l'essai)")
    return r


def analyser_echelon_couple(t, omega_L, i_a, t_echelon, consigne_vitesse, couple_avant,
                            couple_apres):
    """Échelon de couple résistif : rejet de la perturbation par la boucle de vitesse."""
    avant_w, apres_t, apres_w = _decouper(t, omega_L, t_echelon)
    avant_i, _, apres_i = _decouper(t, i_a, t_echelon)
    r = Resultat("Essai : échelon de couple résistif")
    if not avant_w or len(apres_w) < 10:
        r.remarques.append("pas assez d'échantillons avant ou après l'échelon")
        return r

    w0 = _moyenne(avant_w)
    w_fin = _valeur_finale(apres_w)
    # Plus grand écart de vitesse causé par la perturbation (signé : négatif = ralentissement)
    ecart = max((v - w0 for v in apres_w), key=abs)
    bande = TOLERANCE_RETABLISSEMENT * abs(consigne_vitesse) if consigne_vitesse else 0.0
    t_retab = _temps_hors_bande(apres_t, apres_w, consigne_vitesse, bande, t_echelon) if bande else None

    r.ajouter("Couple résistif", couple_avant, "→ {:g} N·m".format(couple_apres), "{:g}")
    r.ajouter("Consigne de vitesse", consigne_vitesse, "rad/s")
    r.ajouter("ω_L avant l'échelon", w0, "rad/s")
    r.ajouter("Écart maximal de ω_L", ecart, "rad/s", "{:.3f}")
    if consigne_vitesse:
        r.ajouter("Écart maximal relatif", ecart / consigne_vitesse * 100.0, "%", "{:.2f}")
    r.ajouter("Temps de rétablissement à 2 %", t_retab, "s", "{:.4f}")
    r.ajouter("Erreur statique", consigne_vitesse - w_fin, "rad/s", "{:.4f}")
    r.ajouter("i_a avant l'échelon", _moyenne(avant_i), "A", "{:.2f}")
    r.ajouter("i_a finale", _valeur_finale(apres_i), "A", "{:.2f}")
    if t_retab is None and bande:
        r.remarques.append("ω_L n'est pas revenue à ±2 % de la consigne avant la fin : allonger l'essai")
    if ecart and _encore_en_mouvement(apres_w, ecart):
        r.remarques.append("ω_L évolue encore à la fin de l'essai : régime établi non atteint "
                           "(allonger l'essai)")
    return r
