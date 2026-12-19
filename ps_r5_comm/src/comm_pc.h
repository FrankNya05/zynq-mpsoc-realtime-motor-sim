/**
 * @file  comm_pc.h
 * @brief R5 coeur 1 : communication avec le PC en UDP (module r5-comm).
 *
 * Trames de donnees  carte -> PC, port 5005 : '<Ifff' = num_pas, i_a, omega_m, omega_L
 * Trames de consigne PC -> carte, port 5006 : '<ff'   = consigne omega_L, couple resistif
 * Format defini dans docs/interfaces.md.
 */
#ifndef COMM_PC_H
#define COMM_PC_H

/* Cree les deux taches UDP (envoi et reception).
 * A appeler une fois l'interface reseau demarree (apres netif_set_up). */
void comm_pc_demarrer(void);

#endif /* COMM_PC_H */
