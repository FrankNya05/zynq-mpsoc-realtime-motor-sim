"""Fenêtre de supervision (module gui).

- Courbes en temps réel : courant d'induit i_a, vitesses omega_m et omega_L (+ consigne).
- Saisie de la consigne de vitesse de la charge (rad/s ou tr/min) et du couple résistif.
- Consigne tracée en escalier, avec un trait vertical à chaque envoi.
- Enregistrement CSV des échantillons reçus, pour la comparaison avec Simulink (rapport).
- « Essai échelon » : enregistrement CSV + échelon envoyé à un instant connu, puis calcul
  du temps de réponse, du dépassement et de l'erreur statique (analyse.py).

Toute la partie réseau est dans communication.py : ici on ne fait que lire la file
d'échantillons et appeler envoyer_consignes().
"""

import csv
import math
import queue
import time
import tkinter as tk
from collections import deque
from tkinter import filedialog, messagebox, ttk

from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg
from matplotlib.figure import Figure

from analyse import analyser_echelon_couple, analyser_echelon_vitesse
from communication import COUPLE_MAX_N_M, DECIMATION, OMEGA_L_MAX_RAD_S, PAS_S, LiaisonCarte

PERIODE_RAFRAICHISSEMENT_MS = 50          # 20 images/s : fluide sans charger le PC
DUREE_MEMOIRE_S = 10.0                    # historique conservé pour l'affichage
POINTS_PAR_S = 1.0 / (PAS_S * DECIMATION)  # 1 000 échantillons/s
# Étendue minimale des axes verticaux : sans elle, en régime établi, l'échelle automatique
# s'étire sur des écarts de 1e-5 rad/s et le moindre bruit remplit tout le graphique.
ETENDUE_MIN_I_A = 2.0        # [A]
ETENDUE_MIN_VITESSE = 5.0    # [rad/s] (convertie si l'affichage est en tr/min)
COUPLE_DEFAUT_N_m = 5.0                   # valeur par défaut de l'énoncé
CONSIGNE_DEFAUT_RAD_S = 100.0
RAD_S_VERS_TR_MIN = 60.0 / (2.0 * math.pi)
DUREE_AVANT_ECHELON_S = 1.0               # essai : enregistrement avant l'échelon (état initial)
STYLE_ENVOI = dict(color="0.45", lw=0.9, ls=":")  # trait vertical à chaque envoi de consigne


def lire_reel(texte: str) -> float:
    """Convertit une saisie en nombre ; accepte la virgule décimale (« 5,5 »)."""
    return float(texte.strip().replace(",", "."))


class Interface:
    def __init__(self, racine: tk.Tk, liaison: LiaisonCarte):
        self.racine = racine
        self.liaison = liaison

        # Historique des échantillons (taille fixe : les plus anciens sont oubliés)
        taille = int(DUREE_MEMOIRE_S * POINTS_PAR_S)
        self.t = deque(maxlen=taille)
        self.i_a = deque(maxlen=taille)
        self.omega_m = deque(maxlen=taille)
        self.omega_L = deque(maxlen=taille)

        self.consigne_envoyee_rad_s = None     # rien de tracé tant qu'aucune consigne n'est envoyée
        self.couple_envoye_N_m = None
        # Envois de consigne : [t_simulation, consigne_rad_s, traits verticaux] pour l'escalier.
        # t_simulation vaut None si rien n'a encore été reçu : il prend la valeur du 1er échantillon.
        self.envois = []
        self.essai = None                       # essai échelon en cours (dict) ou None
        self.en_pause = False
        self.fichier_csv = None
        self.ecrivain_csv = None
        self.recues_precedentes = 0
        self.instant_debit = time.monotonic()

        racine.title("GEI-1093 — Supervision moteur CC + convertisseur abaisseur")
        racine.protocol("WM_DELETE_WINDOW", self.fermer)
        self._construire_bandeau()
        self._construire_commandes()
        self._construire_graphiques()

        racine.bind("<Return>", lambda _e: self.envoyer())
        self.racine.after(PERIODE_RAFRAICHISSEMENT_MS, self.rafraichir)
        self.racine.after(1000, self.mettre_a_jour_etat)

    # ================================================================ construction
    def _construire_bandeau(self) -> None:
        bandeau = ttk.Frame(self.racine, padding=(8, 4))
        bandeau.pack(side=tk.TOP, fill=tk.X)
        ttk.Label(bandeau, text=f"Carte : {self.liaison.ip_carte}").pack(side=tk.LEFT)
        self.lbl_etat = tk.Label(bandeau, text="En attente de données…", fg="white", bg="#b36b00",
                                 padx=8)
        self.lbl_etat.pack(side=tk.LEFT, padx=10)
        self.lbl_stats = ttk.Label(bandeau, text="")
        self.lbl_stats.pack(side=tk.LEFT)

    def _construire_commandes(self) -> None:
        panneau = ttk.Frame(self.racine, padding=8)
        panneau.pack(side=tk.RIGHT, fill=tk.Y)
        # Deux onglets, pour que la fenêtre tienne sur un écran d'ordinateur portable
        onglets = ttk.Notebook(panneau)
        onglets.pack(fill=tk.BOTH, expand=True)
        cadre = ttk.Frame(onglets, padding=4)
        validation = ttk.Frame(onglets, padding=4)
        onglets.add(cadre, text="Commande")
        onglets.add(validation, text="Validation")

        # --- Consignes ------------------------------------------------------------
        consignes = ttk.LabelFrame(cadre, text="Consignes", padding=8)
        consignes.pack(fill=tk.X)

        ttk.Label(consignes, text="Vitesse de la charge ω_L*").grid(row=0, column=0, columnspan=2,
                                                                   sticky="w")
        self.var_consigne = tk.StringVar(value=f"{CONSIGNE_DEFAUT_RAD_S:g}")
        ttk.Entry(consignes, textvariable=self.var_consigne, width=10).grid(row=1, column=0,
                                                                           sticky="w")
        self.var_unite = tk.StringVar(value="rad/s")
        choix = ttk.Combobox(consignes, textvariable=self.var_unite, values=("rad/s", "tr/min"),
                             width=7, state="readonly")
        choix.grid(row=1, column=1, padx=(4, 0))
        choix.bind("<<ComboboxSelected>>", self.changer_unite)

        ttk.Label(consignes, text="Couple résistif T_L [N·m]").grid(row=2, column=0, columnspan=2,
                                                                   sticky="w", pady=(8, 0))
        self.var_couple = tk.StringVar(value=f"{COUPLE_DEFAUT_N_m:g}")
        ttk.Entry(consignes, textvariable=self.var_couple, width=10).grid(row=3, column=0,
                                                                         sticky="w")

        ttk.Label(consignes, text=f"Bornes : 0–{OMEGA_L_MAX_RAD_S:g} rad/s, "
                                  f"0–{COUPLE_MAX_N_M:g} N·m",
                  foreground="gray", wraplength=200).grid(row=4, column=0, columnspan=2,
                                                          sticky="w", pady=(6, 0))
        self.btn_envoyer = ttk.Button(consignes, text="Envoyer (Entrée)", command=self.envoyer)
        self.btn_envoyer.grid(row=6, column=0, columnspan=2, sticky="ew", pady=(8, 0))
        self.lbl_envoye = ttk.Label(consignes, text="Aucune consigne envoyée", foreground="gray",
                                    wraplength=200)
        self.lbl_envoye.grid(row=7, column=0, columnspan=2, sticky="w", pady=(4, 0))

        # --- Valeurs instantanées -------------------------------------------------
        valeurs = ttk.LabelFrame(cadre, text="Valeurs actuelles", padding=8)
        valeurs.pack(fill=tk.X, pady=(6, 0))
        self.lbl_valeurs = ttk.Label(valeurs, text="—", font=("Consolas", 11), justify=tk.LEFT)
        self.lbl_valeurs.pack(anchor="w")

        # --- Affichage ------------------------------------------------------------
        affichage = ttk.LabelFrame(cadre, text="Affichage", padding=8)
        affichage.pack(fill=tk.X, pady=(6, 0))
        ttk.Label(affichage, text="Fenêtre [s]").grid(row=0, column=0, sticky="w")
        self.var_fenetre = tk.StringVar(value="5")
        ttk.Combobox(affichage, textvariable=self.var_fenetre, values=("1", "2", "5", "10"),
                     width=5, state="readonly").grid(row=0, column=1, padx=(4, 0))
        self.btn_pause = ttk.Button(affichage, text="Pause", command=self.basculer_pause)
        self.btn_pause.grid(row=1, column=0, columnspan=2, sticky="ew", pady=(8, 0))

        # --- Enregistrement -------------------------------------------------------
        enreg = ttk.LabelFrame(validation, text="Enregistrement CSV", padding=8)
        enreg.pack(fill=tk.X)
        self.btn_csv = ttk.Button(enreg, text="Démarrer l'enregistrement CSV",
                                  command=self.basculer_enregistrement)
        self.btn_csv.pack(fill=tk.X)
        self.lbl_csv = ttk.Label(enreg, text="", foreground="gray", wraplength=220)
        self.lbl_csv.pack(anchor="w", pady=(4, 0))

        # --- Essai échelon ----------------------------------------------------------
        essai = ttk.LabelFrame(validation, text="Essai échelon", padding=8)
        essai.pack(fill=tk.X, pady=(6, 0))
        self.var_type_essai = tk.StringVar(value="vitesse")
        ttk.Radiobutton(essai, text="Vitesse", value="vitesse", variable=self.var_type_essai,
                        command=self._maj_unite_essai).grid(row=0, column=0, sticky="w")
        ttk.Radiobutton(essai, text="Couple", value="couple", variable=self.var_type_essai,
                        command=self._maj_unite_essai).grid(row=0, column=1, sticky="w")
        ttk.Label(essai, text="Valeur finale").grid(row=1, column=0, sticky="w", pady=(6, 0))
        self.var_valeur_essai = tk.StringVar(value="150")
        ttk.Entry(essai, textvariable=self.var_valeur_essai, width=8).grid(row=2, column=0,
                                                                           sticky="w")
        self.lbl_unite_essai = ttk.Label(essai, text="rad/s")
        self.lbl_unite_essai.grid(row=2, column=1, sticky="w")
        ttk.Label(essai, text="Durée après l'échelon [s]").grid(row=3, column=0, columnspan=2,
                                                               sticky="w", pady=(6, 0))
        self.var_duree_essai = tk.StringVar(value="3")
        ttk.Combobox(essai, textvariable=self.var_duree_essai, values=("1", "2", "3", "5", "8"),
                     width=5, state="readonly").grid(row=4, column=0, sticky="w")
        self.btn_essai = ttk.Button(essai, text="Lancer l'essai", command=self.lancer_essai)
        self.btn_essai.grid(row=5, column=0, columnspan=2, sticky="ew", pady=(8, 0))
        self.lbl_essai = ttk.Label(essai, text="", foreground="gray", wraplength=220)
        self.lbl_essai.grid(row=6, column=0, columnspan=2, sticky="w", pady=(4, 0))

    def _construire_graphiques(self) -> None:
        self.figure = Figure(figsize=(9, 6), dpi=100, layout="constrained")
        self.ax_i = self.figure.add_subplot(2, 1, 1)
        self.ax_w = self.figure.add_subplot(2, 1, 2, sharex=self.ax_i)

        (self.ligne_i,) = self.ax_i.plot([], [], color="#c0392b", lw=1.2, label="i_a")
        self.ax_i.set_ylabel("Courant d'induit i_a [A]")
        self.ax_i.grid(True, alpha=0.3)
        self.ax_i.ticklabel_format(axis="y", useOffset=False)

        (self.ligne_wm,) = self.ax_w.plot([], [], color="#2471a3", lw=1.0, label="ω_m (rotor)")
        (self.ligne_wL,) = self.ax_w.plot([], [], color="#1e8449", lw=1.4, label="ω_L (charge)")
        (self.ligne_cons,) = self.ax_w.plot([], [], color="black", lw=1.0, ls="--",
                                            drawstyle="steps-post", label="consigne ω_L*")
        self.ax_w.plot([], [], label="envoi de consigne", **STYLE_ENVOI)   # entrée de légende
        self.ax_w.set_xlabel("Temps de simulation [s]")
        self.ax_w.grid(True, alpha=0.3)
        self.ax_w.ticklabel_format(axis="y", useOffset=False)
        self.ax_w.legend(loc="upper left", fontsize=9)
        self._etiqueter_axe_vitesse()

        self.canevas = FigureCanvasTkAgg(self.figure, master=self.racine)
        self.canevas.get_tk_widget().pack(side=tk.LEFT, fill=tk.BOTH, expand=True)

    def _etiqueter_axe_vitesse(self) -> None:
        self.ax_w.set_ylabel(f"Vitesse [{self.var_unite.get()}]")

    # ================================================================ consignes
    def facteur_vitesse(self) -> float:
        """Facteur rad/s -> unité affichée."""
        return RAD_S_VERS_TR_MIN if self.var_unite.get() == "tr/min" else 1.0

    def changer_unite(self, _evenement=None) -> None:
        """Convertit la valeur saisie pour qu'elle garde le même sens physique."""
        try:
            valeur = lire_reel(self.var_consigne.get())
            if self.var_unite.get() == "tr/min":
                valeur *= RAD_S_VERS_TR_MIN
            else:
                valeur /= RAD_S_VERS_TR_MIN
            self.var_consigne.set(f"{valeur:.1f}")
            if self.var_type_essai.get() == "vitesse":
                v = lire_reel(self.var_valeur_essai.get())
                v = v * RAD_S_VERS_TR_MIN if self.var_unite.get() == "tr/min" else v / RAD_S_VERS_TR_MIN
                self.var_valeur_essai.set(f"{v:.1f}")
        except ValueError:
            pass
        self._etiqueter_axe_vitesse()
        self._maj_unite_essai()

    def _maj_unite_essai(self) -> None:
        self.lbl_unite_essai.config(
            text=self.var_unite.get() if self.var_type_essai.get() == "vitesse" else "N·m")

    def verifier_bornes(self, consigne_rad_s: float, couple: float):
        """Renvoie un message d'erreur si la carte refuserait ces consignes, sinon None.

        Mêmes tests que la tâche de réception du R5 cœur 1 (0 ≤ ω_L* ≤ 200 rad/s,
        0 ≤ T_L ≤ 50 N·m) : une consigne hors bornes y est ignorée sans réponse.
        """
        u, k = self.var_unite.get(), self.facteur_vitesse()
        if consigne_rad_s < 0:
            return ("Le convertisseur abaisseur ne fournit pas de tension négative : "
                    "la consigne de vitesse doit être positive ou nulle.")
        if consigne_rad_s > OMEGA_L_MAX_RAD_S:
            maximum = f"{OMEGA_L_MAX_RAD_S:g} rad/s"
            if u != "rad/s":
                maximum = f"{OMEGA_L_MAX_RAD_S * k:.0f} {u} ({maximum})"
            return (f"La consigne de vitesse dépasse la borne de la carte : {maximum} au maximum.\n"
                    "La carte ignorerait cette trame.")
        if couple < 0:
            return "Le couple résistif doit être positif ou nul."
        if couple > COUPLE_MAX_N_M:
            return (f"Le couple résistif dépasse la borne de la carte : {COUPLE_MAX_N_M:g} N·m "
                    "au maximum.\nLa carte ignorerait cette trame.")
        return None

    def envoyer(self) -> None:
        if self.essai:
            return                                   # bouton désactivé pendant un essai
        try:
            consigne = lire_reel(self.var_consigne.get())
            couple = lire_reel(self.var_couple.get())
        except ValueError:
            messagebox.showerror("Saisie invalide", "La consigne et le couple doivent être des nombres.")
            return
        consigne_rad_s = consigne / self.facteur_vitesse()   # la carte attend des rad/s
        erreur = self.verifier_bornes(consigne_rad_s, couple)
        if erreur:
            messagebox.showerror("Consigne refusée", erreur)
            return
        self._envoyer(consigne_rad_s, couple)

    def _envoyer(self, consigne_rad_s: float, couple: float) -> bool:
        """Envoie des consignes déjà vérifiées et les note pour l'affichage et le CSV."""
        try:
            self.liaison.envoyer_consignes(consigne_rad_s, couple)
        except OSError as erreur:
            messagebox.showerror("Envoi impossible", f"Échec de l'envoi UDP : {erreur}")
            return False
        self.consigne_envoyee_rad_s = consigne_rad_s
        self.couple_envoye_N_m = couple
        t_envoi = self.t[-1] if self.t else None
        traits = [] if t_envoi is None else [ax.axvline(t_envoi, **STYLE_ENVOI)
                                             for ax in (self.ax_i, self.ax_w)]
        self.envois.append([t_envoi, consigne_rad_s, traits])
        self.lbl_envoye.config(
            text=f"Envoyé à {time.strftime('%H:%M:%S')} : {consigne_rad_s:.1f} rad/s "
                 f"({consigne_rad_s * RAD_S_VERS_TR_MIN:.0f} tr/min), {couple:g} N·m",
            foreground="black")
        return True

    # ================================================================ affichage
    def basculer_pause(self) -> None:
        self.en_pause = not self.en_pause
        self.btn_pause.config(text="Reprendre" if self.en_pause else "Pause")

    def vider_historique(self) -> None:
        for d in (self.t, self.i_a, self.omega_m, self.omega_L):
            d.clear()
        for envoi in self.envois:                  # les anciens instants n'ont plus de sens
            for trait in envoi[2]:
                trait.remove()
        self.envois = []           # la consigne en cours reste tracée en trait horizontal

    def _dater_envoi_en_attente(self, t_s: float) -> None:
        """Un envoi fait avant tout échantillon reçu prend l'instant du premier échantillon."""
        for envoi in self.envois:
            if envoi[0] is None:
                envoi[0] = t_s
                envoi[2] = [ax.axvline(t_s, **STYLE_ENVOI) for ax in (self.ax_i, self.ax_w)]

    def _oublier_anciens_envois(self) -> None:
        """Garde le dernier envoi sorti de l'historique : il donne le début de l'escalier."""
        t_debut = self.t[0]
        while len(self.envois) > 1 and self.envois[1][0] is not None and self.envois[1][0] <= t_debut:
            for trait in self.envois.pop(0)[2]:
                trait.remove()

    def rafraichir(self) -> None:
        """Appelée toutes les 50 ms : vide la file, enregistre, met à jour les courbes."""
        nouveaux = 0
        while True:
            try:
                e = self.liaison.file.get_nowait()
            except queue.Empty:
                break
            if self.t and e.t_s < self.t[-1]:
                self.vider_historique()            # carte relancée : on repart de zéro
                if self.essai:
                    self._terminer_essai(abandon="la carte a été relancée pendant l'essai")
            if not self.t:
                self._dater_envoi_en_attente(e.t_s)
            if self.essai:
                self.essai["t"].append(e.t_s)
                self.essai["omega_L"].append(e.omega_L_rad_s)
                self.essai["i_a"].append(e.i_a_A)
            self.t.append(e.t_s)
            self.i_a.append(e.i_a_A)
            self.omega_m.append(e.omega_m_rad_s)
            self.omega_L.append(e.omega_L_rad_s)
            if self.ecrivain_csv:
                self.ecrivain_csv.writerow([e.num_pas, f"{e.t_s:.6f}", f"{e.i_a_A:.6g}",
                                            f"{e.omega_m_rad_s:.6g}", f"{e.omega_L_rad_s:.6g}",
                                            self._format_csv(self.consigne_envoyee_rad_s),
                                            self._format_csv(self.couple_envoye_N_m)])
            nouveaux += 1

        if nouveaux:
            self._oublier_anciens_envois()
            if self.essai:
                self._avancer_essai()
            if not self.en_pause:
                self._tracer()
        self.racine.after(PERIODE_RAFRAICHISSEMENT_MS, self.rafraichir)

    @staticmethod
    def _format_csv(valeur) -> str:
        return "" if valeur is None else f"{valeur:.6g}"

    def _tracer(self) -> None:
        fenetre_s = float(self.var_fenetre.get())
        t_fin = self.t[-1]
        n = min(len(self.t), int(fenetre_s * POINTS_PAR_S))
        # Seule la fenêtre visible est convertie en listes, pas tout l'historique.
        t = list(self.t)[-n:]
        k = self.facteur_vitesse()
        self.ligne_i.set_data(t, list(self.i_a)[-n:])
        self.ligne_wm.set_data(t, [w * k for w in list(self.omega_m)[-n:]])
        self.ligne_wL.set_data(t, [w * k for w in list(self.omega_L)[-n:]])
        self._tracer_consigne(t_fin - fenetre_s, t_fin, k)

        self.ax_i.set_xlim(t_fin - fenetre_s, t_fin)
        for ax, etendue_min in ((self.ax_i, ETENDUE_MIN_I_A),
                                (self.ax_w, ETENDUE_MIN_VITESSE * k)):
            # set_ylim() ci-dessous coupe l'échelle automatique de l'axe : la remettre à chaque fois
            ax.set_autoscaley_on(True)
            ax.relim()
            ax.autoscale_view(scalex=False, scaley=True)
            bas, haut = ax.get_ylim()
            if haut - bas < etendue_min:
                milieu = 0.5 * (bas + haut)
                ax.set_ylim(milieu - 0.5 * etendue_min, milieu + 0.5 * etendue_min)
        self.canevas.draw_idle()

        u = self.var_unite.get()
        self.lbl_valeurs.config(text=f"i_a = {self.i_a[-1]:8.2f} A\n"
                                     f"ω_m = {self.omega_m[-1] * k:8.2f} {u}\n"
                                     f"ω_L = {self.omega_L[-1] * k:8.2f} {u}\n"
                                     f"t   = {t_fin:8.3f} s")

    def _tracer_consigne(self, t_debut: float, t_fin: float, k: float) -> None:
        """Consigne en escalier (drawstyle steps-post) : une marche à chaque envoi."""
        dates = [(t, c) for t, c, _ in self.envois if t is not None]
        if not dates:
            if self.consigne_envoyee_rad_s is not None:          # après une relance de la carte
                c = self.consigne_envoyee_rad_s * k
                self.ligne_cons.set_data([t_debut, t_fin], [c, c])
            return
        # Valeur au début de la fenêtre : celle du dernier envoi fait avant (s'il y en a un)
        avant = [c for t, c in dates if t <= t_debut]
        xs, ys = ([t_debut], [avant[-1] * k]) if avant else ([], [])
        for t, c in dates:
            if t > t_debut:
                xs.append(t)
                ys.append(c * k)
        if xs:
            xs.append(t_fin)
            ys.append(ys[-1])                  # prolonge la dernière marche jusqu'à maintenant
        self.ligne_cons.set_data(xs, ys)

    def mettre_a_jour_etat(self) -> None:
        """Une fois par seconde : état de la liaison, débit et pertes."""
        s = self.liaison.lire_statistiques()
        maintenant = time.monotonic()
        debit = (s.recues - self.recues_precedentes) / (maintenant - self.instant_debit)
        self.recues_precedentes, self.instant_debit = s.recues, maintenant

        if s.recues == 0:
            self.lbl_etat.config(text="En attente de données…", bg="#b36b00")
        elif maintenant - s.derniere_reception > 1.0:
            self.lbl_etat.config(text="Plus de données (câble, IP ou carte ?)", bg="#a93226")
        else:
            self.lbl_etat.config(text="Réception OK", bg="#1e8449")
        total = s.recues + s.perdues
        taux = 100.0 * s.perdues / total if total else 0.0
        self.lbl_stats.config(text=f"{debit:5.0f} trames/s   reçues : {s.recues}   "
                                   f"perdues : {s.perdues} ({taux:.2f} %)   "
                                   f"mal formées : {s.mal_formees}")
        self.racine.after(1000, self.mettre_a_jour_etat)

    # ================================================================ enregistrement
    def basculer_enregistrement(self) -> None:
        if self.fichier_csv is None:
            chemin = filedialog.asksaveasfilename(
                defaultextension=".csv", filetypes=[("CSV", "*.csv")],
                initialfile=time.strftime("mesure_%Y%m%d_%H%M%S.csv"))
            if chemin:
                self._ouvrir_csv(chemin)
        else:
            self._fermer_csv()

    def _ouvrir_csv(self, chemin: str) -> bool:
        try:
            self.fichier_csv = open(chemin, "w", newline="", encoding="utf-8")
        except OSError as erreur:
            messagebox.showerror("Fichier inaccessible", f"Impossible de créer {chemin} : {erreur}")
            return False
        self.ecrivain_csv = csv.writer(self.fichier_csv)
        self.ecrivain_csv.writerow(["num_pas", "t_s", "i_a_A", "omega_m_rad_s",
                                    "omega_L_rad_s", "consigne_omega_L_rad_s",
                                    "couple_resistif_N_m"])
        self.btn_csv.config(text="Arrêter l'enregistrement")
        self.lbl_csv.config(text=f"Enregistrement en cours : {chemin}")
        return True

    def _fermer_csv(self) -> None:
        if self.fichier_csv:
            nom = self.fichier_csv.name
            self.fichier_csv.close()
            self.fichier_csv = self.ecrivain_csv = None
            self.btn_csv.config(text="Démarrer l'enregistrement CSV")
            self.lbl_csv.config(text=f"Enregistré : {nom}")

    # ================================================================ essai échelon
    def lancer_essai(self) -> None:
        """Prépare l'essai : vérifications, choix du fichier, début de l'enregistrement.

        L'échelon lui-même est envoyé plus tard par _avancer_essai(), une fois
        DUREE_AVANT_ECHELON_S de temps de simulation enregistré (état initial).
        """
        if self.essai:
            return
        if not self.t:
            messagebox.showerror("Pas de données", "Aucune donnée reçue de la carte : impossible "
                                 "de lancer un essai.")
            return
        if self.fichier_csv:
            messagebox.showerror("Enregistrement en cours", "Arrêtez d'abord l'enregistrement CSV "
                                 "manuel : l'essai crée son propre fichier.")
            return
        if self.consigne_envoyee_rad_s is None or self.couple_envoye_N_m is None:
            messagebox.showerror("État initial inconnu",
                                 "Envoyez d'abord les consignes de départ (bouton « Envoyer ») et "
                                 "attendez le régime établi : l'essai part de cet état.")
            return
        try:
            valeur = lire_reel(self.var_valeur_essai.get())
        except ValueError:
            messagebox.showerror("Saisie invalide", "La valeur finale doit être un nombre.")
            return

        type_essai = self.var_type_essai.get()
        w0, c0 = self.consigne_envoyee_rad_s, self.couple_envoye_N_m
        if type_essai == "vitesse":
            w1, c1 = valeur / self.facteur_vitesse(), c0
            depart, arrivee, unite = w0, w1, "rad/s"
        else:
            w1, c1 = w0, valeur
            depart, arrivee, unite = c0, c1, "N·m"
        erreur = self.verifier_bornes(w1, c1)
        if erreur:
            messagebox.showerror("Consigne refusée", erreur)
            return
        if abs(arrivee - depart) < 1e-9:
            messagebox.showerror("Pas d'échelon", f"La valeur finale est égale à la valeur actuelle "
                                 f"({depart:g} {unite}) : il n'y aurait pas d'échelon.")
            return

        nom = time.strftime(f"essai_{type_essai}_{depart:g}-{arrivee:g}_%Y%m%d_%H%M%S.csv")
        chemin = filedialog.asksaveasfilename(defaultextension=".csv", filetypes=[("CSV", "*.csv")],
                                              initialfile=nom.replace("/", "_"))
        if not chemin or not self._ouvrir_csv(chemin):
            return

        self.essai = dict(type=type_essai, chemin=chemin, etat="avant", t_debut=self.t[-1],
                          t_echelon=None, duree_apres=float(self.var_duree_essai.get()),
                          w0=w0, c0=c0, w1=w1, c1=c1, depart=depart, arrivee=arrivee, unite=unite,
                          t=[], omega_L=[], i_a=[])
        for bouton in (self.btn_envoyer, self.btn_csv, self.btn_essai):
            bouton.state(["disabled"])
        self.lbl_essai.config(text=f"Enregistrement de l'état initial ({DUREE_AVANT_ECHELON_S:g} s)…",
                              foreground="black")

    def _avancer_essai(self) -> None:
        """Appelée à chaque rafraîchissement pendant un essai (temps de simulation de la carte)."""
        e, t = self.essai, self.t[-1]
        if e["etat"] == "avant" and t - e["t_debut"] >= DUREE_AVANT_ECHELON_S:
            if not self._envoyer(e["w1"], e["c1"]):
                self._terminer_essai(abandon="échec de l'envoi de l'échelon")
                return
            e["etat"], e["t_echelon"] = "apres", t
            # Les champs de saisie reprennent les consignes réellement appliquées par l'essai :
            # un « Envoyer » ultérieur ne doit pas annuler l'échelon sans qu'on le voie.
            self.var_consigne.set(f"{e['w1'] * self.facteur_vitesse():.1f}")
            self.var_couple.set(f"{e['c1']:g}")
            self.lbl_essai.config(text=f"Échelon envoyé à t = {t:.3f} s ({e['depart']:g} → "
                                       f"{e['arrivee']:g} {e['unite']}), enregistrement de la "
                                       f"réponse ({e['duree_apres']:g} s)…")
        elif e["etat"] == "apres" and t - e["t_echelon"] >= e["duree_apres"]:
            self._terminer_essai()

    def _terminer_essai(self, abandon: str = "") -> None:
        e, self.essai = self.essai, None
        self._fermer_csv()
        for bouton in (self.btn_envoyer, self.btn_csv, self.btn_essai):
            bouton.state(["!disabled"])
        if abandon:
            self.lbl_essai.config(text=f"Essai abandonné : {abandon}.", foreground="#a93226")
            return

        if e["type"] == "vitesse":
            resultat = analyser_echelon_vitesse(e["t"], e["omega_L"], e["i_a"], e["t_echelon"], e["w1"])
        else:
            resultat = analyser_echelon_couple(e["t"], e["omega_L"], e["i_a"], e["t_echelon"],
                                               e["w1"], e["c0"], e["c1"])
        entete = (f"Fichier de mesures : {e['chemin']}\n"
                  f"Instant de l'échelon (temps de simulation de la carte) : {e['t_echelon']:.3f} s\n"
                  f"Enregistrement : {DUREE_AVANT_ECHELON_S:g} s avant, {e['duree_apres']:g} s après\n\n")
        texte = entete + resultat.en_texte()
        chemin_resume = e["chemin"].rsplit(".", 1)[0] + "_resultats.txt"
        try:
            with open(chemin_resume, "w", encoding="utf-8") as f:
                f.write(texte + "\n")
        except OSError:
            chemin_resume = "(non enregistré)"
        self.lbl_essai.config(text=f"Essai terminé. Résultats : {chemin_resume}", foreground="black")
        self._afficher_resultats(resultat.titre, texte)

    def _afficher_resultats(self, titre: str, texte: str) -> None:
        fenetre = tk.Toplevel(self.racine)
        fenetre.title(titre)
        zone = tk.Text(fenetre, width=78, height=texte.count("\n") + 2, font=("Consolas", 10),
                       padx=8, pady=8)
        zone.insert("1.0", texte)
        zone.config(state="disabled")          # sélectionnable et copiable, mais pas modifiable
        zone.pack(fill=tk.BOTH, expand=True)
        ttk.Button(fenetre, text="Fermer", command=fenetre.destroy).pack(pady=6)

    def fermer(self) -> None:
        if self.essai:
            self._terminer_essai(abandon="fenêtre fermée")
        self._fermer_csv()
        self.liaison.arreter()
        self.racine.destroy()
