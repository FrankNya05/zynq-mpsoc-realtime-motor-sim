/*
 * ps_a53_mecanique - Doublure du FPGA (mode DOUBLURE_FPGA)
 *
 * En attendant le .xsa du FPGA, l'A53 calcule lui-meme le buck et l'induit
 * avec les coefficients du module fpga (buck_coeffs_doublure.h), au pas de
 * 200 ns, 50 sous-pas par pas de 10 us, MLI de 250 sous-pas (20 kHz) avec le
 * rapport cyclique fige en debut de periode : meme algorithme que
 * fpga/sim/modele_bit_a_bit.py, en double au lieu de Q.32.
 *
 * Code C portable (aucune dependance Xilinx) : teste sur PC contre le modele
 * entier au bit pres du FPGA.
 */
#ifndef DOUBLURE_FPGA_H
#define DOUBLURE_FPGA_H

#include <stdint.h>

typedef struct {
    double   x[3];        /* -i_L (A), v_C (V), i_a (A)                       */
    int      sw;          /* diode : 1 = passante                             */
    uint32_t cpt_mli;     /* 0..249 (pas de 200 ns)                           */
    uint32_t rapport;     /* rapport applique, fige au debut de la periode    */
    uint32_t num_pas;     /* compteur de pas de 10 us (comme NUM_PAS)         */
} doublure_fpga_t;

void doublure_fpga_init(doublure_fpga_t *d);

/* Un pas de 10 us = 50 sous-pas de 200 ns.
 *   rapport_demande : 0..250 (registre RAPPORT ecrit par le R5 coeur 0)
 *   e_V             : f.c.e.m. ke*omega_m ecrite par l'A53 au pas precedent
 * Retourne i_a (A) fige a la fin du pas (equivalent de IA au top_10us). */
double doublure_fpga_pas_10us(doublure_fpga_t *d, uint32_t rapport_demande, double e_V);

#endif /* DOUBLURE_FPGA_H */
