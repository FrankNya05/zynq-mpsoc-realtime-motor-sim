# fpga

Sources matérielles du système, exécutées dans la logique programmable du MPSoC.

- Modèle d'état du convertisseur abaisseur et de l'induit, pas de calcul de 200 ns
- Générateur MLI à 20 kHz
- Base de temps commune et signalisation des pas de calcul vers les processeurs

| Dossier | Contenu |
|---|---|
| `src/` | Sources VHDL / Verilog |
| `sim/` | Bancs d'essai |
| `constraints/` | Contraintes `.xdc` |

Le projet Vivado se reconstruit à partir des scripts du dossier [`vivado/`](../vivado).
