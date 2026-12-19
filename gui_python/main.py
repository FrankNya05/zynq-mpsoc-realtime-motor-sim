"""Point d'entrée de l'interface PC (module gui).

Utilisation :
    python main.py                       # carte en 192.168.1.10 (docs/interfaces.md)
    python main.py --carte 127.0.0.1     # test avec ps_r5_comm/sim/simulateur_carte.py
"""

import argparse
import sys
import tkinter as tk
from tkinter import messagebox

from communication import IP_CARTE_DEFAUT, PORT_CONSIGNES, PORT_DONNEES, LiaisonCarte
from interface import Interface


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--carte", default=IP_CARTE_DEFAUT, help="adresse IP de la carte")
    parser.add_argument("--port-donnees", type=int, default=PORT_DONNEES,
                        help="port UDP où le PC reçoit les données")
    parser.add_argument("--port-consignes", type=int, default=PORT_CONSIGNES,
                        help="port UDP où la carte reçoit les consignes")
    args = parser.parse_args()

    racine = tk.Tk()
    try:
        liaison = LiaisonCarte(args.carte, args.port_donnees, args.port_consignes)
    except OSError as erreur:
        racine.withdraw()
        messagebox.showerror("Port indisponible",
                             f"Impossible d'écouter sur le port UDP {args.port_donnees} : {erreur}\n"
                             "Une autre interface (ou recepteur_test.py) est-elle déjà ouverte ?")
        sys.exit(1)

    Interface(racine, liaison)
    liaison.demarrer()
    racine.mainloop()


if __name__ == "__main__":
    main()
