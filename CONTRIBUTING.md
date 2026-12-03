# Guide de contribution

## Principes

1. La branche `main` contient uniquement du travail relu. On n'y pousse jamais directement : chaque modification passe par une *pull request*.
2. Chaque membre travaille dans le dossier de son module. Une modification hors de son dossier se fait en accord avec la personne responsable.
3. Seules les **sources** sont versionnées. Tout ce qu'un outil peut régénérer (projets Vivado, BSP Vitis, exécutables, fichiers `.mat`) reste en local.
4. Les interfaces communes (`docs/interfaces.md`, carte mémoire, format des trames, *block design*) ne changent qu'après accord des modules concernés.

## Mise en route

```bash
git clone https://github.com/FrankNya05/zynq-mpsoc-realtime-motor-sim.git
cd zynq-mpsoc-realtime-motor-sim
git switch -c <prefixe>/<sujet>        # exemple : a53/modele-mecanique
```

| Module | Dossier | Préfixe de branche |
|---|---|---|
| FPGA | `fpga/`, `vivado/` | `fpga/` |
| Modèle mécanique (A53) | `ps_a53_mecanique/` | `a53/` |
| Asservissement (R5 cœur 0) | `ps_r5_controle/` | `r5-controle/` |
| Communication (R5 cœur 1) | `ps_r5_comm/` | `r5-comm/` |
| Interface PC | `gui_python/` | `gui/` |
| MATLAB | `matlab/` | `matlab/` |
| Documentation | `docs/` | `docs/` |

## Importer un travail déjà commencé

Le travail existant est **copié** dans le dossier du module. Seuls les fichiers sources sont repris, l'historique local reste dans l'ancien dépôt.

1. Créer une branche `<prefixe>/import-initial`.
2. Copier les sources selon le tableau de la section suivante.
3. Lancer `git status` et vérifier qu'aucun fichier généré ou volumineux n'apparaît.
4. Valider, pousser la branche et ouvrir une *pull request* vers `main`.

```bash
git add ps_a53_mecanique/
git commit -m "a53: importe le modèle mécanique existant"
git push -u origin a53/import-initial
```

## Ce qui est versionné

| Outil | À versionner | À ne pas versionner |
|---|---|---|
| Vivado | Sources HDL (`.vhd`, `.v`, `.sv`) et contraintes (`.xdc`) dans `fpga/` ; scripts produits par `write_bd_tcl` et `write_project_tcl` dans `vivado/` | Dossier de projet complet, `.runs`, `.cache`, `.gen`, `.sim`, `.Xil`, `.bit`, `.dcp`, `.xsa`, journaux |
| Vitis | `src/` de chaque application (`.c`, `.h`, `lscript.ld`) et le README du module | Plateformes, BSP, `Debug/`, `Release/`, `.metadata`, `.elf` |
| MATLAB | Scripts `.m`, modèles `.slx` | `.mat`, `slprj/`, `.slxc`, code généré |
| Python | Sources `.py`, `requirements.txt` | Environnements virtuels, `__pycache__` |

Exporter le *block design* et le projet Vivado depuis la console Tcl :

```tcl
write_bd_tcl      -force <dépôt>/vivado/design_1.tcl
write_project_tcl -force <dépôt>/vivado/recreer_projet.tcl
```

## Messages de validation

Format : `<module>: <verbe à l'infinitif ou au présent> <objet>`, en une ligne de 72 caractères au plus.

```
r5-controle: ajoute la saturation de l'intégrateur du PI de courant
fpga: corrige la sélection des matrices en conduction discontinue
docs: complète la carte mémoire partagée
```

## Pull requests

- Une *pull request* par sujet, de taille raisonnable.
- Décrire ce qui change, comment cela a été testé (simulation, carte) et l'impact éventuel sur les interfaces.
- Au moins une relecture par un autre membre avant la fusion.
