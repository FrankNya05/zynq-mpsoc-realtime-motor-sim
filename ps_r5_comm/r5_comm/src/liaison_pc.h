/**
 * @file  liaison_pc.h
 * @brief Liaison carte <-> PC, indépendante du support (série ou UDP).
 *
 * Deux réalisations, une seule compilée selon LIAISON_UDP (config_r5_comm.h) :
 *   liaison_serie.c : UART0 à 921 600 bauds, trames de Khady (ps_r5_comm/src/comm_serie.c)
 *   liaison_udp.c   : GEM2, UDP 192.168.1.10 -> 192.168.1.1:5005, consignes sur le port 5006
 * Le contenu utile est le même dans les deux cas (docs/interfaces.md) :
 *   données   '<Ifff' = num_pas, i_a, omega_m, omega_L
 *   consignes '<ff'   = omega_L*, T_L
 */
#ifndef LIAISON_PC_H
#define LIAISON_PC_H

#include "tampon_circulaire.h"

/* Nom affiché dans le bilan ("SERIE" ou "UDP"). */
const char *liaison_nom(void);

/* Prépare le support. Appelée depuis une tâche, avant les autres tâches. 0 = OK. */
int liaison_init(void);

/* Envoie un échantillon. 0 = envoyé. Appelée par la seule tâche d'envoi. */
int liaison_envoyer(const echantillon_t *e);

/* Attend la prochaine trame de consignes (bloquant). 0 = trame bien formée reçue.
 * Appelée par la seule tâche de réception. Les bornes sont vérifiées par l'appelant. */
int liaison_recevoir(float *omega_L_rad_s, float *couple_N_m);

/* Nombre de trames reçues abîmées ou de mauvaise taille (pour le bilan). */
unsigned liaison_trames_rejetees(void);

/* Lignes de diagnostic ajoutées au bilan (UDP : compteurs du contrôleur Ethernet GEM2). */
void liaison_diagnostic(void);

#endif
