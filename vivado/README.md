# vivado

Scripts et fichiers de référence du projet Vivado 2022.2 (carte ZUBoard 1CG), sans versionner le projet complet.

| Fichier | Contenu |
|---|---|
| `bd_buck.tcl` | *block design* `bd_buck`, produit par `write_bd_tcl` : PS (HPM0 LPD 32 bits, IRQ0, `pl_clk0` 100 MHz), reset, interconnect AXI, `buck_axi` (adresse `0x8000_0000`), Concat des interruptions, ILA |
| `carte_axi_buck.xsa` | plateforme matérielle de référence pour Vitis, **bitstream inclus** (seul `.xsa` versionné, exception du `.gitignore`) |
| `synth_buck_coeur.tcl` | synthèse hors contexte du cœur seul |

## Utiliser le `.xsa` dans Vitis 2022.2

*File → New → Application Project → Create a new platform from hardware (XSA)* → `vivado/carte_axi_buck.xsa`,
*Generate boot components* coché. Lancer avec *Program FPGA* et *Initialize using FSBL*.

## Reconstruire le projet

1. Créer un projet RTL pour la carte `avnet-tria:zuboard_1cg:part0:1.2` (puce `xczu1cg-sbva484-1-e`), en VHDL.
2. Ajouter les sources de `fpga/src/` : `buck_coeffs_pkg.vhd`, `base_temps.vhd`, `gen_mli.vhd`, `buck_coeur.vhd`, `buck_top.vhd`, `buck_axi.vhd`.
3. Dans la console Tcl, depuis la racine du dépôt :

```tcl
source vivado/bd_buck.tcl
make_wrapper -files [get_files bd_buck.bd] -top -import
```

4. *Generate Bitstream*, puis *File → Export → Export Hardware* (*Include bitstream*).

## Mettre à jour le script

Avec le *block design* ouvert :

```tcl
write_bd_tcl -force vivado/bd_buck.tcl
```

Les fichiers de carte ZUBoard 1CG (Avnet) doivent être installés dans `<Vivado>/2022.2/data/boards/board_files`.
