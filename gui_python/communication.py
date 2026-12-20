"""Communication UDP entre le PC et la carte (module gui).

Reprend tel quel le protocole de docs/interfaces.md :

    Données   carte -> PC, port 5005 : '<Ifff' = num_pas, i_a [A], omega_m [rad/s], omega_L [rad/s]
    Consignes PC -> carte, port 5006 : '<ff'   = omega_L* [rad/s], T_L [N.m]

La réception tourne dans un thread séparé, parce que recvfrom() est bloquant :
appelé dans la boucle de la fenêtre, il figerait l'interface. Le thread range
chaque échantillon décodé dans une file (queue.Queue) que l'interface vide
périodiquement. Le thread ne fait que recevoir et décoder ; tout l'affichage
reste dans le thread de la fenêtre (Tkinter n'est pas sûr entre threads).
"""

import queue
import socket
import struct
import threading
import time
from dataclasses import dataclass

# --- Valeurs de docs/interfaces.md (à garder identiques au code du R5 cœur 1) ---
IP_CARTE_DEFAUT = "192.168.1.10"
PORT_DONNEES = 5005           # carte -> PC
PORT_CONSIGNES = 5006         # PC -> carte
FORMAT_DONNEES = "<Ifff"      # 16 octets, little-endian
FORMAT_CONSIGNES = "<ff"      # 8 octets, little-endian
TAILLE_DONNEES = struct.calcsize(FORMAT_DONNEES)
PAS_S = 10e-6                 # un pas de synchronisation = 10 us
DECIMATION = 100              # la carte envoie 1 pas sur 100, soit 1 échantillon par ms
# Bornes des consignes acceptées par la carte (ps_r5_comm/r5_comm/src/config_r5_comm.h).
# Une trame hors bornes y est ignorée sans réponse : l'interface la refuse donc avant l'envoi.
OMEGA_L_MAX_RAD_S = 200.0     # R5 cœur 0 : OMEGA_MAX
COUPLE_MAX_N_M = 50.0         # A53 : TL_MAX_N_M


@dataclass
class Echantillon:
    """Un échantillon reçu de la carte."""
    num_pas: int              # compteur de pas de 10 us du FPGA
    t_s: float                # temps de simulation = num_pas * 10 us
    i_a_A: float              # courant d'induit
    omega_m_rad_s: float      # vitesse du rotor
    omega_L_rad_s: float      # vitesse de la charge


@dataclass
class Statistiques:
    """Compteurs de qualité de la liaison, lus par l'interface."""
    recues: int = 0           # trames correctes
    perdues: int = 0          # trames manquantes, déduites des sauts de num_pas
    mal_formees: int = 0      # trames de mauvaise taille
    redemarrages: int = 0     # num_pas qui revient en arrière (carte relancée)
    derniere_reception: float = 0.0   # instant PC (time.monotonic) de la dernière trame


class LiaisonCarte:
    """Gère le socket UDP : réception des données et envoi des consignes."""

    def __init__(self, ip_carte: str = IP_CARTE_DEFAUT, port_donnees: int = PORT_DONNEES,
                 port_consignes: int = PORT_CONSIGNES):
        self.ip_carte = ip_carte
        self.port_consignes = port_consignes
        self.file = queue.Queue()             # échantillons en attente d'affichage
        self.stats = Statistiques()
        self._verrou = threading.Lock()       # protège self.stats
        self._actif = False

        # Un seul socket : il écoute sur le port 5005 et sert aussi à envoyer vers 5006.
        self._sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self._sock.bind(("0.0.0.0", port_donnees))
        if hasattr(socket, "SIO_UDP_CONNRESET"):
            # Windows : sans cette option, un envoi vers un port fermé fait échouer
            # les recvfrom suivants (erreur 10054). Sans effet sur les autres systèmes.
            self._sock.ioctl(socket.SIO_UDP_CONNRESET, False)
        self._sock.settimeout(0.5)            # pour pouvoir arrêter le thread proprement
        self._thread = threading.Thread(target=self._boucle_reception, daemon=True)

    # ------------------------------------------------------------------ réception
    def demarrer(self) -> None:
        self._actif = True
        self._thread.start()

    def arreter(self) -> None:
        self._actif = False
        self._thread.join(timeout=1.0)
        self._sock.close()

    def _boucle_reception(self) -> None:
        dernier_pas = None
        while self._actif:
            try:
                trame, _ = self._sock.recvfrom(64)
            except socket.timeout:
                continue
            except OSError:
                # Sous Windows, recvfrom peut lever une erreur si un envoi précédent
                # n'a trouvé personne (port fermé côté carte) : on l'ignore.
                if not self._actif:
                    break
                continue

            if len(trame) != TAILLE_DONNEES:
                with self._verrou:
                    self.stats.mal_formees += 1
                continue

            num_pas, i_a, omega_m, omega_L = struct.unpack(FORMAT_DONNEES, trame)

            with self._verrou:
                if dernier_pas is not None:
                    if num_pas < dernier_pas:
                        # Compteur revenu en arrière : la carte a été relancée.
                        self.stats.redemarrages += 1
                    elif num_pas > dernier_pas + DECIMATION:
                        # UDP ne retransmet pas : on compte les trames sautées.
                        self.stats.perdues += (num_pas - dernier_pas) // DECIMATION - 1
                dernier_pas = num_pas
                self.stats.recues += 1
                self.stats.derniere_reception = time.monotonic()

            self.file.put(Echantillon(num_pas, num_pas * PAS_S, i_a, omega_m, omega_L))

    def lire_statistiques(self) -> Statistiques:
        """Copie des compteurs (lecture cohérente depuis le thread de la fenêtre)."""
        with self._verrou:
            return Statistiques(**vars(self.stats))

    # ------------------------------------------------------------------ envoi
    def envoyer_consignes(self, omega_L_rad_s: float, couple_resistif_N_m: float) -> None:
        """Envoie une trame de consigne (8 octets) au R5 cœur 1.

        La trame contient toujours les deux valeurs : modifier une seule consigne
        renvoie aussi la valeur actuelle de l'autre.
        """
        trame = struct.pack(FORMAT_CONSIGNES, omega_L_rad_s, couple_resistif_N_m)
        self._sock.sendto(trame, (self.ip_carte, self.port_consignes))
