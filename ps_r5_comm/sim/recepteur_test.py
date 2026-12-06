"""Récepteur de test (module r5-comm).

Écoute les trames de données de la carte (ou de simulateur_carte.py), vérifie
leur format et affiche une ligne par seconde : débit reçu, pertes et dernières
valeurs. Peut aussi envoyer une consigne pour tester le chemin PC -> carte.

Utilisation :
    python recepteur_test.py
    python recepteur_test.py --consigne 150 --couple 3 --carte 127.0.0.1
"""

import argparse
import socket
import struct
import time

PORT_DONNEES = 5005
PORT_CONSIGNES = 5006
FORMAT_DONNEES = "<Ifff"
FORMAT_CONSIGNES = "<ff"
DECIMATION = 100


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--carte", default="127.0.0.1", help="adresse IP de la carte")
    parser.add_argument("--consigne", type=float, help="consigne de vitesse à envoyer [rad/s]")
    parser.add_argument("--couple", type=float, default=5.0, help="couple résistif [N.m]")
    parser.add_argument("--duree", type=float, default=0.0, help="durée en secondes (0 = sans fin)")
    args = parser.parse_args()

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("0.0.0.0", PORT_DONNEES))
    sock.settimeout(1.0)

    if args.consigne is not None:
        sock.sendto(struct.pack(FORMAT_CONSIGNES, args.consigne, args.couple),
                    (args.carte, PORT_CONSIGNES))
        print(f"Consigne envoyée : {args.consigne} rad/s, {args.couple} N.m")

    taille = struct.calcsize(FORMAT_DONNEES)
    recues = perdues = mauvaises = 0
    dernier_pas = None
    debut = time.time()
    prochain_affichage = debut + 1.0
    valeurs = (0, 0.0, 0.0, 0.0)
    while args.duree <= 0 or time.time() - debut < args.duree:
        try:
            trame, _ = sock.recvfrom(64)
        except socket.timeout:
            print("Aucune trame depuis 1 s")
            continue
        if len(trame) != taille:
            mauvaises += 1
            continue
        valeurs = struct.unpack(FORMAT_DONNEES, trame)
        if dernier_pas is not None and valeurs[0] != dernier_pas + DECIMATION:
            perdues += max(0, (valeurs[0] - dernier_pas) // DECIMATION - 1)
        dernier_pas = valeurs[0]
        recues += 1
        if time.time() >= prochain_affichage:
            num_pas, i_a, omega_m, omega_L = valeurs
            print(f"{recues:6d} trames ({perdues} perdues, {mauvaises} mal formées) | "
                  f"pas {num_pas:9d}  i_a = {i_a:7.2f} A  "
                  f"omega_m = {omega_m:7.2f} rad/s  omega_L = {omega_L:7.2f} rad/s")
            prochain_affichage += 1.0


if __name__ == "__main__":
    main()
