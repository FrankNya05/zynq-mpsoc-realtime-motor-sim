# Banc d'essai sur PC du contrôleur C

Vérifie que le code C (`../src/`) calcule exactement le même rapport cyclique que le sous-système
`Controleur_R5` de `matlab/asservissement/asservissement_cascade.slx`.

**Principe :** on enregistre dans Simulink, à chaque pas de la boucle de courant (50 µs), les cinq mesures
reçues par `Controleur_R5` et le `d` qu'il calcule. Le programme `rejouer` donne ces mêmes mesures au code C
et compare les deux `d`. Le procédé n'est pas simulé en C : on teste le contrôleur seul.

## Étapes
1. Dans Simulink, lancer `asservissement_cascade.slx` (bloc *To Workspace* `journal_ctrl` dans `Controleur_R5`).
2. Dans MATLAB : `exporter_journal_controleur` → crée `journal_controleur.csv` dans ce dossier.
3. Compiler et rejouer (WSL ou MSYS2, avec `gcc`), en deux versions :
   ```
   # code tel qu'il tourne sur le R5 (intégrateur du PI de courant borné à 0, exigence de l'énoncé)
   gcc -O2 -std=c99 -Wall -I../src rejouer.c ../src/pi.c ../src/controle.c -lm -o rejouer
   ./rejouer journal_controleur.csv resultat_c.csv
   python comparer.py resultat_c.csv comparaison_simulink_c.png

   # même code sans la borne, comme le bloc PI_Courant de Simulink
   gcc -O2 -std=c99 -Wall -DSANS_BORNE_INTEGRATEUR -I../src rejouer.c ../src/pi.c ../src/controle.c -lm -o rejouer_sans_borne
   ./rejouer_sans_borne journal_controleur.csv resultat_c_sans_borne.csv
   python comparer.py resultat_c_sans_borne.csv comparaison_simulink_c_sans_borne.png
   ```

## Lecture des résultats

- **Sans borne :** le C et Simulink décrivent le même régulateur ; l'écart attendu est l'arrondi `float`/`double`
  (de l'ordre de 10⁻⁶ sur `d`). C'est la preuve que la traduction est exacte.
- **Avec borne :** les deux sont identiques tant que l'intégrateur du PI de courant reste positif. Quand il
  atteint 0 (fin de la montée en vitesse), le C le bloque, Simulink non : un petit écart apparaît sur `d`.

Les fichiers `.csv` sont régénérables et ne sont pas versionnés.
