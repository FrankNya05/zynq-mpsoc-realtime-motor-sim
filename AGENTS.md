# Instructions pour les assistants de programmation

Ce fichier s'adresse aux assistants de programmation (Claude Code, Codex, Copilot, Cursor, etc.) utilisés par les membres
de l'équipe. Il définit comment intervenir sur ce dépôt, en particulier pour Git. Le suivre strictement.
En cas de doute ou de situation non couverte ici, **s'arrêter et demander à l'utilisateur** plutôt que de supposer.

## 1. Contexte du dépôt

Simulation temps réel d'un moteur CC alimenté par un convertisseur abaisseur, répartie sur un MPSoC Zynq UltraScale+
(FPGA, Cortex-A53, deux Cortex-R5). Dépôt unique, un dossier par module :

| Dossier | Module | Préfixe de branche |
|---|---|---|
| `fpga/` | HDL : modèle électrique, MLI, base de temps (`src/`, `sim/`, `constraints/`) | `fpga/` |
| `vivado/` | Scripts Tcl de reconstruction du projet Vivado | `fpga/` |
| `ps_a53_mecanique/` | Application bare-metal Cortex-A53 | `a53/` |
| `ps_r5_controle/` | Application Cortex-R5 cœur 0 (asservissement) | `r5-controle/` |
| `ps_r5_comm/` | Application Cortex-R5 cœur 1 (FreeRTOS + lwIP) | `r5-comm/` |
| `gui_python/` | Interface PC en Python | `gui/` |
| `matlab/` | Scripts et modèles MATLAB/Simulink | `matlab/` |
| `docs/` | Interfaces, budget temporel, validation | `docs/` |

## 2. Avant toute opération Git

1. Demander à l'utilisateur sur quel module il travaille, si ce n'est pas évident. Ne toucher qu'au dossier de ce module.
2. Vérifier l'état : `git status` et `git branch --show-current`.
3. Récupérer les nouveautés : `git fetch origin`.
4. Si la branche courante est `main`, créer une branche de travail avant de modifier quoi que ce soit :
   `git switch -c <prefixe>/<sujet-court-en-minuscules>` (exemple : `r5-controle/pi-courant`).

## 3. Ce qui peut être versionné

N'ajouter que des sources écrites à la main, dans le dossier du module :

| Outil | Fichiers autorisés | Emplacement |
|---|---|---|
| HDL | `.vhd`, `.v`, `.sv`, `.xdc` | `fpga/src/`, `fpga/sim/`, `fpga/constraints/` |
| Vivado | `.tcl` produits par `write_bd_tcl` / `write_project_tcl` | `vivado/` |
| Vitis | `.c`, `.h`, `lscript.ld` du dossier `src/` de l'application | `ps_*/src/` |
| MATLAB | `.m`, `.slx` | `matlab/` |
| Python | `.py`, `requirements.txt` | `gui_python/` |
| Documentation | `.md`, figures `.png`/`.svg` de taille modeste | `docs/` ou README du module |

## 4. Ce qui ne doit jamais être versionné

- Dossiers et fichiers générés par Vivado : `*.runs/`, `*.cache/`, `*.gen/`, `*.sim/`, `*.hw/`, `*.ip_user_files/`, `.Xil/`, `*.xpr`, `*.bit`, `*.dcp`, `*.xsa`, `*.ltx`, `*.jou`, `*.log`.
- Fichiers générés par Vitis : plateformes, BSP, `Debug/`, `Release/`, `_ide/`, `.metadata/`, `*.elf`, `*.o`, `*.bin`.
- Fichiers générés par MATLAB : `*.mat`, `slprj/`, `*.slxc`, `*.asv`, code généré par Embedded Coder (sauf si l'utilisateur
  demande explicitement de versionner un code généré destiné à être embarqué ; dans ce cas, seulement les `.c`/`.h` utiles, dans `ps_*/src/`).
- Archives (`.zip`, `.7z`), PDF, documents de cours, projets d'exemple fournis par l'enseignant.
- Identifiants, mots de passe, jetons, adresses personnelles.
- Tout fichier de plus de 5 Mo.

Le `.gitignore` bloque déjà la plupart de ces fichiers. Ne jamais le contourner (`git add -f`) et ne pas le modifier sans l'accord de l'utilisateur.

## 5. Procédure de validation et d'envoi

1. Ajouter les fichiers **un par un ou par dossier du module**, jamais `git add -A` ni `git add .` à la racine :
   `git add ps_r5_controle/src/pid.c ps_r5_controle/src/pid.h`
2. Contrôler ce qui sera validé : `git diff --cached --stat`. Vérifier que chaque fichier respecte les sections 3 et 4
   et qu'aucun ne dépasse 5 Mo. Retirer tout fichier non conforme avec `git restore --staged <fichier>`.
3. Valider avec un message au format `<module>: <description courte>` (72 caractères au plus, en français) :
   `git commit -m "r5-controle: ajoute la saturation de l'intégrateur du PI de courant"`
4. Pousser la branche : `git push -u origin <branche>`.
5. Ouvrir une *pull request* vers `main` (interface GitHub ou `gh pr create --base main`), en remplissant le modèle proposé.
6. Montrer à l'utilisateur la liste des fichiers envoyés et le lien de la *pull request*.

## 6. Importer un travail local existant

Quand un membre possède déjà un projet local pour son module :

1. Créer la branche `<prefixe>/import-initial` depuis `main` à jour.
2. **Copier** (ne pas déplacer) uniquement les fichiers autorisés de la section 3 vers le dossier du module.
   - Projet Vitis : copier le contenu de `<application>/src/` vers `ps_<module>/src/`.
   - Projet Vivado : copier les sources HDL vers `fpga/src/` et les contraintes vers `fpga/constraints/` ; demander à
     l'utilisateur d'exécuter dans la console Tcl de Vivado :
     `write_bd_tcl -force <dépôt>/vivado/design_1.tcl` puis `write_project_tcl -force <dépôt>/vivado/recreer_projet.tcl`.
   - Projet MATLAB : copier les `.m` et `.slx` vers `matlab/`.
3. Ne pas importer l'historique Git de l'ancien dépôt (pas de `subtree`, pas de fusion d'historiques non liés).
4. Compléter le README du module : plateforme Vitis, processeur, système (standalone ou FreeRTOS), options du BSP,
   étapes de compilation et de test.
5. Suivre la section 5.

## 7. Opérations interdites

- Pousser sur `main`, fusionner une *pull request* soi-même, ou forcer un envoi (`git push --force`, `--force-with-lease`).
- Réécrire un historique déjà poussé (`rebase` d'une branche partagée, `commit --amend` après envoi, `reset --hard` sur une branche distante).
- Supprimer des branches ou des fichiers appartenant à un autre module.
- Modifier `docs/interfaces.md`, le `.gitignore`, ce fichier ou les fichiers d'un autre module sans demande explicite de l'utilisateur.
- Résoudre un conflit en écrasant le travail d'un autre membre. En cas de conflit, présenter les deux versions à l'utilisateur et le laisser décider.

## 8. Mise à jour d'une branche

Pour intégrer les nouveautés de `main` dans une branche de travail non encore fusionnée :

```bash
git fetch origin
git merge origin/main
```

Utiliser `merge` (pas `rebase`). En cas de conflit, appliquer la dernière règle de la section 7.

## 9. Conventions de code

- Commentaires et noms de variables cohérents avec le reste du module ; commentaires en français.
- Unités SI dans les noms ou les commentaires (`omega_L_rad_s`, `i_a_A`).
- Toute valeur partagée entre modules (adresses, formats, périodes) est définie dans `docs/interfaces.md` et reprise telle quelle dans le code.
- Pas d'affichage console (`xil_printf`, `printf`) dans les boucles temps réel.
