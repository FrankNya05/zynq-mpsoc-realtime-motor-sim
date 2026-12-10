/*
 * ps_a53_mecanique - Doublure du FPGA : voir doublure_fpga.h
 */
#include "doublure_fpga.h"
#include "buck_coeffs_doublure.h"

#define SOUS_PAS_PAR_PAS 50U    /* 50 x 200 ns = 10 us          */
#define PERIODE_MLI      250U   /* 250 x 200 ns = 50 us (20 kHz) */

void doublure_fpga_init(doublure_fpga_t *d)
{
    d->x[0] = d->x[1] = d->x[2] = 0.0;
    d->sw = 0;
    d->cpt_mli = 0;
    d->rapport = 0;
    d->num_pas = 0;
}

/* Termes constants pendant un pas de 10 us : V_s et e ne changent pas, on
 * precalcule B*u (3 par mode) et D1*u (1 par mode) une fois par pas au lieu
 * de 50 fois. Il reste 12 multiplications-additions par sous-pas. */
typedef struct { double bu[4][3]; double du[4]; } termes_u_t;

static void calculer_termes_u(termes_u_t *t, double e_V)
{
    for (int m = 0; m < 4; m++) {
        t->du[m] = BUCK_D1[m * 2 + 0] * BUCK_VS_V + BUCK_D1[m * 2 + 1] * e_V;
        for (int i = 0; i < 3; i++)
            t->bu[m][i] = BUCK_B[(m * 3 + i) * 2 + 0] * BUCK_VS_V
                        + BUCK_B[(m * 3 + i) * 2 + 1] * e_V;
    }
}

/* Un sous-pas de 200 ns, meme algorithme que pas_entier() du module fpga :
 * tension de la diode avec l'etat courant, choix du mode, puis x(k+1). */
static inline void sous_pas(double x[3], int *sw, int gw, const termes_u_t *t)
{
    int mode = 2 * gw + *sw;
    const double *c = &BUCK_C1[mode * 3];
    double v_diode = (c[0] * x[0] + c[1] * x[1]) + (c[2] * x[2] + t->du[mode]);
    *sw = (v_diode <= BUCK_SEUIL_V) ? 1 : 0;
    mode = 2 * gw + *sw;

    const double *a = &BUCK_A[mode * 9];
    const double *bu = t->bu[mode];
    double n0 = (a[0] * x[0] + a[1] * x[1]) + (a[2] * x[2] + bu[0]);
    double n1 = (a[3] * x[0] + a[4] * x[1]) + (a[5] * x[2] + bu[1]);
    double n2 = (a[6] * x[0] + a[7] * x[1]) + (a[8] * x[2] + bu[2]);
    x[0] = n0; x[1] = n1; x[2] = n2;
}

double doublure_fpga_pas_10us(doublure_fpga_t *d, uint32_t rapport_demande, double e_V)
{
    termes_u_t t;
    calculer_termes_u(&t, e_V);
    if (rapport_demande > PERIODE_MLI) rapport_demande = PERIODE_MLI;
    double x[3] = { d->x[0], d->x[1], d->x[2] };
    int sw = d->sw;
    uint32_t cpt = d->cpt_mli, rapport = d->rapport;
    for (uint32_t j = 0; j < SOUS_PAS_PAR_PAS; j++) {
        if (cpt == 0U) rapport = rapport_demande;           /* fige au top_mli */
        sous_pas(x, &sw, cpt < rapport, &t);
        cpt = (cpt + 1U == PERIODE_MLI) ? 0U : cpt + 1U;
    }
    d->x[0] = x[0]; d->x[1] = x[1]; d->x[2] = x[2];
    d->sw = sw;
    d->cpt_mli = cpt;
    d->rapport = rapport;
    d->num_pas++;
    return d->x[2];
}
