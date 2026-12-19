"""Pont port serie <-> UDP : relie la carte (cable micro-USB, COM3) a l'interface d'Alliya.

PLAN B en attendant l'Ethernet. La carte envoie ses trames sur le port serie
(comm_serie.c, 921600 bauds) ; ce programme les renvoie en UDP sur 127.0.0.1:5005,
exactement comme le ferait la carte en Ethernet. Dans l'autre sens, il recoit les
consignes de l'interface sur 127.0.0.1:5006 et les ecrit sur le port serie.

    Carte --serie--> pont --UDP 5005--> interface   (donnees '<Ifff')
    Carte <--serie-- pont <--UDP 5006-- interface   (consignes '<ff')

Utilisation (fermer d'abord le terminal serie de Vitis : un seul programme peut ouvrir COM3) :

    pip install pyserial
    python pont_serie_udp.py --port COM3
    python gui_python/main.py --carte 127.0.0.1      # dans un autre terminal

Les messages texte de la carte (xil_printf) sont affiches ici, a la place du terminal Vitis.
"""

import argparse
import socket
import struct
import sys
import threading
import time

import serial  # pyserial

ENTETE_DONNEES = b"\xAA\x55"
ENTETE_CONSIGNE = b"\xA5\x5A"
TAILLE_DONNEES = 16           # '<Ifff'
TAILLE_CONSIGNES = 8          # '<ff'
TAILLE_TRAME = 2 + TAILLE_DONNEES + 1


def xor(octets: bytes) -> int:
    x = 0
    for o in octets:
        x ^= o
    return x


class Pont:
    def __init__(self, port: str, bauds: int, ip_gui: str, port_donnees: int, port_consignes: int):
        self.serie = serial.Serial(port, bauds, timeout=0.05)
        self.dest = (ip_gui, port_donnees)
        self.sock_tx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock_rx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock_rx.bind(("127.0.0.1", port_consignes))
        self.sock_rx.settimeout(0.5)
        self.actif = True
        # Statistiques
        self.trames = 0
        self.rejetees = 0
        self.consignes = 0
        self.dernier_pas = None
        self.sauts = 0
        self._texte = bytearray()

    # ---------------------------------------------------------------- carte -> PC
    def _afficher_texte(self, octets: bytes) -> None:
        """Accumule les octets hors trame et affiche les lignes completes."""
        for o in octets:
            if o in (10, 13):
                if self._texte:
                    ligne = self._texte.decode("ascii", errors="replace")
                    print(f"[carte] {ligne}")
                    self._texte.clear()
            elif 32 <= o < 127:
                self._texte.append(o)
            # autres octets (bruit au changement de vitesse) : ignores

    def boucle_serie(self) -> None:
        tampon = bytearray()
        while self.actif:
            tampon += self.serie.read(4096)
            while True:
                i = tampon.find(ENTETE_DONNEES)
                if i < 0:
                    # Garder le dernier octet : il peut etre le debut d'une entete
                    self._afficher_texte(tampon[:-1])
                    del tampon[:-1]
                    break
                if i > 0:
                    self._afficher_texte(tampon[:i])
                    del tampon[:i]
                if len(tampon) < TAILLE_TRAME:
                    break                       # trame incomplete : attendre la suite
                donnees = bytes(tampon[2:2 + TAILLE_DONNEES])
                if tampon[TAILLE_TRAME - 1] != xor(donnees):
                    self.rejetees += 1
                    del tampon[:1]              # fausse entete : chercher plus loin
                    continue
                del tampon[:TAILLE_TRAME]
                self._transmettre(donnees)

    def _transmettre(self, donnees: bytes) -> None:
        num_pas = struct.unpack_from("<I", donnees)[0]
        if self.dernier_pas is not None and num_pas != self.dernier_pas + 100:
            self.sauts += 1
        self.dernier_pas = num_pas
        self.sock_tx.sendto(donnees, self.dest)
        self.trames += 1

    # ---------------------------------------------------------------- PC -> carte
    def boucle_consignes(self) -> None:
        while self.actif:
            try:
                trame, _ = self.sock_rx.recvfrom(64)
            except socket.timeout:
                continue
            except OSError:
                continue
            if len(trame) != TAILLE_CONSIGNES:
                continue
            omega, couple = struct.unpack("<ff", trame)
            self.serie.write(ENTETE_CONSIGNE + trame + bytes([xor(trame)]))
            self.consignes += 1
            print(f"[pont]  consigne envoyee a la carte : w_L = {omega:.1f} rad/s, T_L = {couple:.1f} N.m")

    # ---------------------------------------------------------------- lancement
    def lancer(self) -> None:
        threading.Thread(target=self.boucle_serie, daemon=True).start()
        threading.Thread(target=self.boucle_consignes, daemon=True).start()
        precedent, t0 = 0, time.monotonic()
        try:
            while True:
                time.sleep(2.0)
                t1 = time.monotonic()
                debit = (self.trames - precedent) / (t1 - t0)
                precedent, t0 = self.trames, t1
                print(f"[pont]  {debit:6.0f} trames/s | total {self.trames} | rejetees {self.rejetees}"
                      f" | sauts de num_pas {self.sauts} | consignes {self.consignes}")
        except KeyboardInterrupt:
            self.actif = False
            print("\n[pont]  arret")


def main() -> int:
    p = argparse.ArgumentParser(description="Pont port serie <-> UDP pour l'interface de supervision")
    p.add_argument("--port", default="COM3", help="port serie de la carte (defaut COM3)")
    p.add_argument("--bauds", type=int, default=921600, help="vitesse (defaut 921600, comme comm_serie.c)")
    p.add_argument("--ip-gui", default="127.0.0.1", help="adresse de l'interface (defaut 127.0.0.1)")
    p.add_argument("--port-donnees", type=int, default=5005)
    p.add_argument("--port-consignes", type=int, default=5006)
    a = p.parse_args()
    try:
        pont = Pont(a.port, a.bauds, a.ip_gui, a.port_donnees, a.port_consignes)
    except serial.SerialException as e:
        print(f"Impossible d'ouvrir {a.port} : {e}\n"
              "-> Fermer le terminal serie de Vitis (bouton X rouge), puis relancer.")
        return 1
    print(f"[pont]  {a.port} a {a.bauds} bauds  <->  UDP {a.ip_gui}:{a.port_donnees} / consignes sur :{a.port_consignes}")
    pont.lancer()
    return 0


if __name__ == "__main__":
    sys.exit(main())
