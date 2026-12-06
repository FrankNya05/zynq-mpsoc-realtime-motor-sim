"""Simulateur de la carte, côté réseau (module r5-comm).

Imite ce que fera le Cortex-R5 cœur 1 : il envoie au PC les trames de données
décimées et reçoit les consignes, au format de docs/interfaces.md.
Les valeurs sont fictives (réponses du premier ordre), mais le format, les ports
et le débit sont ceux de la carte : l'interface Python peut être développée et
testée sans la ZUBoard.

Utilisation :
    python simulateur_carte.py                  # envoie vers 127.0.0.1 (même PC)
    python simulateur_carte.py --pc 192.168.1.1 # envoie vers un autre PC

Trame de données  (port 5005) : '<Ifff' = num_pas, i_a [A], omega_m [rad/s], omega_L [rad/s]
Trame de consigne (port 5006) : '<ff'   = omega_L* [rad/s], T_L [N.m]
"""

import argparse
import math
import socket
import struct
import time

PORT_DONNEES = 5005          # carte -> PC
PORT_CONSIGNES = 5006        # PC -> carte
FORMAT_DONNEES = "<Ifff"     # 16 octets, little-endian
FORMAT_CONSIGNES = "<ff"     # 8 octets, little-endian
PAS_S = 10e-6                # pas de synchronisation : 10 us
DECIMATION = 100             # un échantillon envoyé tous les 100 pas = 1 ms
PERIODE_ENVOI_S = PAS_S * DECIMATION


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--pc", default="127.0.0.1", help="adresse IP du PC qui affiche")
    parser.add_argument("--duree", type=float, default=0.0,
                        help="durée en secondes (0 = sans fin)")
    args = parser.parse_args()

    envoi = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    reception = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    reception.bind(("0.0.0.0", PORT_CONSIGNES))
    reception.setblocking(False)

    consigne_omega_L = 100.0     # rad/s
    couple_resistif = 5.0        # N.m, valeur par défaut de l'énoncé
    omega_L = 0.0
    omega_m = 0.0
    num_pas = 0
    tau_s = 0.3                  # constante de temps fictive de la vitesse

    print(f"Envoi des données vers {args.pc}:{PORT_DONNEES}, "
          f"consignes attendues sur le port {PORT_CONSIGNES}")
    debut = time.perf_counter()
    prochain = debut
    while args.duree <= 0 or time.perf_counter() - debut < args.duree:
        # Nouvelles consignes envoyées par l'interface ?
        try:
            while True:
                trame, _ = reception.recvfrom(64)
                if len(trame) == struct.calcsize(FORMAT_CONSIGNES):
                    consigne_omega_L, couple_resistif = struct.unpack(FORMAT_CONSIGNES, trame)
                    print(f"Consignes reçues : omega_L* = {consigne_omega_L:.1f} rad/s, "
                          f"T_L = {couple_resistif:.2f} N.m")
        except BlockingIOError:
            pass

        # Modèle fictif : la vitesse rejoint la consigne, le courant suit le couple
        omega_L += (consigne_omega_L - omega_L) * PERIODE_ENVOI_S / tau_s
        omega_m = omega_L + 0.5 * math.sin(2 * math.pi * 40 * num_pas * PAS_S)   # torsion de l'arbre
        i_a = 2.0 * couple_resistif + 5.0 * (consigne_omega_L - omega_L) / max(abs(consigne_omega_L), 1.0) \
            + 0.3 * math.sin(2 * math.pi * 20e3 * num_pas * PAS_S)              # ondulation MLI

        envoi.sendto(struct.pack(FORMAT_DONNEES, num_pas, i_a, omega_m, omega_L),
                     (args.pc, PORT_DONNEES))
        num_pas += DECIMATION

        prochain += PERIODE_ENVOI_S
        attente = prochain - time.perf_counter()
        if attente > 0:
            time.sleep(attente)


if __name__ == "__main__":
    main()
