/*
 * rejouer.c — Banc d'essai sur PC du contrôleur C.
 *
 * Rejoue les entrées enregistrées dans Simulink (sous-système Controleur_R5, une ligne
 * toutes les TS_COURANT) dans controle_pas(), et écrit le d calculé par le C à côté
 * du d calculé par Simulink.
 *
 * Entrée  (CSV, sans en-tête) : wL_ref, wL, wm, ia, iL_neg, d_simulink
 * Sortie  (CSV, avec en-tête) : t, d_simulink, d_c
 *
 * Utilisation : ./rejouer journal_controleur.csv resultat_c.csv
 */
#include <stdio.h>
#include <math.h>
#include "controle.h"
#include "controle_params.h"

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "Utilisation : %s journal_controleur.csv resultat_c.csv\n", argv[0]);
        return 1;
    }
    FILE *fe = fopen(argv[1], "r");
    FILE *fs = fopen(argv[2], "w");
    if (!fe || !fs) { perror("fichier"); return 1; }

    controle_t c;
    controle_init(&c);
    fprintf(fs, "t,d_simulink,d_c\n");

    mesures_t m;
    float d_sim, ecart_max = 0.0f;
    long k = 0;
    while (fscanf(fe, " %f , %f , %f , %f , %f , %f",
                  &m.omega_L_ref, &m.omega_L, &m.omega_m, &m.i_a, &m.i_L_neg, &d_sim) == 6) {
        float d_c = controle_pas(&c, &m);
        float ecart = fabsf(d_c - d_sim);
        if (ecart > ecart_max) ecart_max = ecart;
        fprintf(fs, "%.6f,%.7f,%.7f\n", k * TS_COURANT, d_sim, d_c);
        k++;
    }
    fclose(fe);
    fclose(fs);
    printf("%ld pas rejoués, écart maximal |d_c - d_simulink| = %.3g (soit %.3g pas du registre 0..250)\n",
           k, ecart_max, ecart_max * 250.0f);
    return 0;
}
