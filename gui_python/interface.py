"""Fenêtre de supervision (module gui).

- Courbes en temps réel : courant d'induit i_a, vitesses omega_m et omega_L (+ consigne).
- Saisie de la consigne de vitesse de la charge (rad/s ou tr/min) et du couple résistif.
- Enregistrement CSV des échantillons reçus, pour la comparaison avec Simulink (rapport).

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

from communication import DECIMATION, PAS_S, LiaisonCarte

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
        cadre = ttk.Frame(self.racine, padding=8)
        cadre.pack(side=tk.RIGHT, fill=tk.Y)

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

        ttk.Button(consignes, text="Envoyer (Entrée)", command=self.envoyer).grid(
            row=4, column=0, columnspan=2, sticky="ew", pady=(10, 0))
        self.lbl_envoye = ttk.Label(consignes, text="Aucune consigne envoyée", foreground="gray",
                                    wraplength=200)
        self.lbl_envoye.grid(row=5, column=0, columnspan=2, sticky="w", pady=(4, 0))

        # --- Valeurs instantanées -------------------------------------------------
        valeurs = ttk.LabelFrame(cadre, text="Valeurs actuelles", padding=8)
        valeurs.pack(fill=tk.X, pady=(10, 0))
        self.lbl_valeurs = ttk.Label(valeurs, text="—", font=("Consolas", 11), justify=tk.LEFT)
        self.lbl_valeurs.pack(anchor="w")

        # --- Affichage ------------------------------------------------------------
        affichage = ttk.LabelFrame(cadre, text="Affichage", padding=8)
        affichage.pack(fill=tk.X, pady=(10, 0))
        ttk.Label(affichage, text="Fenêtre [s]").grid(row=0, column=0, sticky="w")
        self.var_fenetre = tk.StringVar(value="5")
        ttk.Combobox(affichage, textvariable=self.var_fenetre, values=("1", "2", "5", "10"),
                     width=5, state="readonly").grid(row=0, column=1, padx=(4, 0))
        self.btn_pause = ttk.Button(affichage, text="Pause", command=self.basculer_pause)
        self.btn_pause.grid(row=1, column=0, columnspan=2, sticky="ew", pady=(8, 0))

        # --- Enregistrement -------------------------------------------------------
        enreg = ttk.LabelFrame(cadre, text="Enregistrement (validation)", padding=8)
        enreg.pack(fill=tk.X, pady=(10, 0))
        self.btn_csv = ttk.Button(enreg, text="Démarrer l'enregistrement CSV",
                                  command=self.basculer_enregistrement)
        self.btn_csv.pack(fill=tk.X)
        self.lbl_csv = ttk.Label(enreg, text="", foreground="gray", wraplength=220)
        self.lbl_csv.pack(anchor="w", pady=(4, 0))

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
                                            label="consigne ω_L*")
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
        except ValueError:
            pass
        self._etiqueter_axe_vitesse()

    def envoyer(self) -> None:
        try:
            consigne = lire_reel(self.var_consigne.get())
            couple = lire_reel(self.var_couple.get())
        except ValueError:
            messagebox.showerror("Saisie invalide", "La consigne et le couple doivent être des nombres.")
            return
        if consigne < 0:
            messagebox.showerror("Consigne invalide",
                                 "Le convertisseur abaisseur ne fournit pas de tension négative : "
                                 "la consigne de vitesse doit être positive ou nulle.")
            return
        if couple < 0:
            messagebox.showerror("Couple invalide", "Le couple résistif doit être positif ou nul.")
            return

        consigne_rad_s = consigne / self.facteur_vitesse()   # la carte attend des rad/s
        try:
            self.liaison.envoyer_consignes(consigne_rad_s, couple)
        except OSError as erreur:
            messagebox.showerror("Envoi impossible", f"Échec de l'envoi UDP : {erreur}")
            return
        self.consigne_envoyee_rad_s = consigne_rad_s
        self.couple_envoye_N_m = couple
        self.lbl_envoye.config(
            text=f"Envoyé à {time.strftime('%H:%M:%S')} : {consigne_rad_s:.1f} rad/s "
                 f"({consigne_rad_s * RAD_S_VERS_TR_MIN:.0f} tr/min), {couple:g} N·m",
            foreground="black")

    # ================================================================ affichage
    def basculer_pause(self) -> None:
        self.en_pause = not self.en_pause
        self.btn_pause.config(text="Reprendre" if self.en_pause else "Pause")

    def vider_historique(self) -> None:
        for d in (self.t, self.i_a, self.omega_m, self.omega_L):
            d.clear()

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

        if nouveaux and not self.en_pause:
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
        if self.consigne_envoyee_rad_s is not None:
            c = self.consigne_envoyee_rad_s * k
            self.ligne_cons.set_data([t_fin - fenetre_s, t_fin], [c, c])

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
            if not chemin:
                return
            self.fichier_csv = open(chemin, "w", newline="", encoding="utf-8")
            self.ecrivain_csv = csv.writer(self.fichier_csv)
            self.ecrivain_csv.writerow(["num_pas", "t_s", "i_a_A", "omega_m_rad_s",
                                        "omega_L_rad_s", "consigne_omega_L_rad_s",
                                        "couple_resistif_N_m"])
            self.btn_csv.config(text="Arrêter l'enregistrement")
            self.lbl_csv.config(text=f"Enregistrement en cours : {chemin}")
        else:
            self._fermer_csv()

    def _fermer_csv(self) -> None:
        if self.fichier_csv:
            nom = self.fichier_csv.name
            self.fichier_csv.close()
            self.fichier_csv = self.ecrivain_csv = None
            self.btn_csv.config(text="Démarrer l'enregistrement CSV")
            self.lbl_csv.config(text=f"Enregistré : {nom}")

    def fermer(self) -> None:
        self._fermer_csv()
        self.liaison.arreter()
        self.racine.destroy()
