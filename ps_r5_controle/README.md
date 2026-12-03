# ps_r5_controle

Application du Cortex-R5 cœur 0 (mode séparé) : commande en cascade du moteur.

- Boucle de vitesse externe : régulateur PI, période multiple entier de la boucle de courant
- Boucle de courant interne : régulateur PI à intégrateur saturé à 0, rapport cyclique borné entre 0 et 1
- Transmission du rapport cyclique au générateur MLI 20 kHz du FPGA

Les sources de l'application sont dans `src/`.
