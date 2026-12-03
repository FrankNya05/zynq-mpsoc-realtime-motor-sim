# vivado

Scripts Tcl permettant de reconstruire le projet Vivado 2022.2 et le *block design* sans versionner le projet complet.

## Reconstruire le projet

Dans la console Tcl de Vivado, depuis la racine du dépôt :

```tcl
source vivado/recreer_projet.tcl
```

## Mettre à jour les scripts

```tcl
write_bd_tcl      -force vivado/design_1.tcl
write_project_tcl -force vivado/recreer_projet.tcl
```

Les fichiers de carte ZUBoard 1CG (Avnet) doivent être installés dans `<Vivado>/2022.2/data/boards/board_files`.
