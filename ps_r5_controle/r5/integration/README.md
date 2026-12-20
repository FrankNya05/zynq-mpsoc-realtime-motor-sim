# Application R5 cœur 0 pour le système intégré

Version de l'application qui tourne avec le vrai FPGA et la vraie mécanique de l'équipe. Elle est séparée de
`../main.c` (tests unitaires sur la carte), qui reste intacte : en cas de problème d'intégration, les essais
unitaires restent disponibles.

| Fichier | Rôle |
|---|---|
| `main_integration.c` | Interruption `top_mli` (n° 122, front montant), un calcul par interruption, contrôle que NUM_PAS avance de 5, journal envoyé par l'UART |
| `es_systeme.c/.h` | Lecture des registres FPGA (IA, IL, NUM_PAS), écriture de RAPPORT, mémoire partagée non cacheable |
| `analyse_integration.py` | Courbes ω_L, i_a, i_Lb, d de la carte, superposées à Simulink si le journal est donné |

Réglages en tête de `main_integration.c` :
- `AVEC_A53` : 0 = essai R5 + FPGA seuls (vitesses forcées à 0 : rotor bloqué, la boucle de vitesse sature et
  la boucle de courant maintient 50 A) ; 1 = système complet.
- `CONSIGNE_MEMOIRE` : 0 = scénario programmé (0 → 100 rad/s à 0,05 s, comme Simulink) pour valider la boucle
  FPGA + A53 + R5 sans la communication ; 1 = consigne écrite par le R5 cœur 1.

Projet Vitis : nouvelle application sur le domaine R5 cœur 0 de la plateforme créée à partir du XSA final, avec
des liens vers `../../src/` (contrôleur) et vers les fichiers de ce dossier. Zone de DDR propre au R5 cœur 0 dans
`lscript.ld`, sans chevaucher la mémoire partagée (0x0700_0000) ni les autres cœurs.
