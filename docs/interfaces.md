# Interfaces entre modules

Document de référence pour tous les échanges entre unités de calcul. Toute modification fait l'objet d'une
*pull request* relue par les modules concernés.

## Synchronisation

| Élément | Valeur retenue | Justification |
|---|---|---|
| Base de temps commune | | |
| Pas du modèle électrique (FPGA) | | |
| Pas du modèle mécanique (A53) | | |
| Période de la boucle de courant (R5) | | |
| Période de la boucle de vitesse (R5) | | |
| Période MLI | 50 µs (20 kHz) | |

## Signaux échangés

| Signal | Producteur → consommateur(s) | Unité | Format | Support | Période |
|---|---|---|---|---|---|
| Courant d'induit `i_a` | FPGA → R5, A53 | A | | | |
| Vitesse du rotor `ω_m` | A53 → FPGA, R5 | rad/s | | | |
| Vitesse de la charge `ω_L` | A53 → R5 | rad/s | | | |
| Rapport cyclique `d` | R5 → FPGA | — (0 à 1) | | | 50 µs |
| Consigne de vitesse `ω_L*` | PC → R5 | rad/s | | | |
| Couple résistif `T_L` | PC → R5 → A53 | N·m | | | |

## Carte mémoire partagée

| Zone | Adresse de base | Taille | Utilisation | Attribut de cache |
|---|---|---|---|---|

## Communication PC ↔ carte

| Élément | Valeur |
|---|---|
| Adresse IP de la carte / masque | |
| Adresse IP du PC | |
| Protocole et port | |
| Format des trames | |
| Facteur de décimation | |
