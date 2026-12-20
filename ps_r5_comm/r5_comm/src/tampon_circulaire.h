/**
 * @file  tampon_circulaire.h
 * @brief Tampon circulaire d'échantillons entre la tâche d'acquisition et la tâche d'envoi.
 *
 * Un seul producteur (tâche d'acquisition, 1 ms) et un seul consommateur (tâche d'envoi).
 * Chaque indice n'est écrit que par un seul côté : aucun verrou n'est nécessaire.
 * Tampon plein : le NOUVEL échantillon est perdu et compté (le producteur ne touche jamais
 * à l'indice du consommateur, sinon la règle « un seul écrivain » serait violée).
 */
#ifndef TAMPON_CIRCULAIRE_H
#define TAMPON_CIRCULAIRE_H

#include "xil_types.h"

/* Un échantillon = exactement une trame de données '<Ifff' (16 octets, little-endian) */
typedef struct {
    u32   num_pas;          /* numéro du pas de 10 us (FPGA, recopié par l'A53) */
    float i_a_A;            /* courant d'induit [A]                             */
    float omega_m_rad_s;    /* vitesse du rotor [rad/s]                         */
    float omega_L_rad_s;    /* vitesse de la charge [rad/s]                     */
} echantillon_t;

_Static_assert(sizeof(echantillon_t) == 16U, "echantillon_t doit faire 16 octets ('<Ifff')");

void tampon_init(void);
int  tampon_deposer(const echantillon_t *e);   /* producteur   : 0 = OK, -1 = plein (perdu) */
int  tampon_retirer(echantillon_t *e);         /* consommateur : 0 = OK, -1 = vide          */
u32  tampon_niveau(void);                      /* échantillons en attente                   */
u32  tampon_niveau_max(void);                  /* plus haut niveau atteint                  */
u32  tampon_pertes(void);                      /* échantillons perdus (tampon plein)        */

#endif
