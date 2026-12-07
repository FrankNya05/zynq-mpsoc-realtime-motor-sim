/*
 * GEI-1093 - Projet de session - Partie 1.2 : modele mecanique (ARM Cortex-A53)
 * Voir mech_model.h pour les equations et les conventions.
 */
#include "mech_model.h"
#include "mech_matrices.h"

#if MECH_TL_ON_LOAD
#define AD MECH_AD_TL_LOAD
#define BD MECH_BD_TL_LOAD
#else
#define AD MECH_AD_TL_MOTOR
#define BD MECH_BD_TL_MOTOR
#endif

void mech_init(mech_state_t *s)
{
    s->wm = 0.0;
    s->wl = 0.0;
    s->theta_s = 0.0;
    s->theta_m = 0.0;
    s->te = 0.0;
    s->k = 0;
}

void mech_step_te(mech_state_t *s, double te, double tl)
{
    /* Copie locale de l'etat x(k) : le calcul de x(k+1) doit utiliser
     * uniquement des valeurs de x(k) (sinon on melange deux instants). */
    const double x0 = s->wm, x1 = s->wl, x2 = s->theta_s;

    /* x(k+1) = Ad*x(k) + Bd*u(k) - ecrit a la main : 15 MAC, pas de boucle,
     * temps d'execution constant (un seul chemin, donc pas de gigue logicielle). */
    const double n0 = AD[0][0]*x0 + AD[0][1]*x1 + AD[0][2]*x2 + BD[0][0]*te + BD[0][1]*tl;
    const double n1 = AD[1][0]*x0 + AD[1][1]*x1 + AD[1][2]*x2 + BD[1][0]*te + BD[1][1]*tl;
    const double n2 = AD[2][0]*x0 + AD[2][1]*x1 + AD[2][2]*x2 + BD[2][0]*te + BD[2][1]*tl;

    /* Position du rotor (affichage) : integration trapezoidale de wm, puis
     * ramenee dans [0, 2*pi[. Elle n'entre PAS dans le modele : l'arbre ne
     * depend que de la torsion theta_s, donc aucun saut quand theta_m "boucle". */
    double th = s->theta_m + 0.5 * MECH_TS_S * (x0 + n0);
    if (th >= MECH_TWO_PI) th -= MECH_TWO_PI;
    else if (th < 0.0)     th += MECH_TWO_PI;

    s->wm = n0;
    s->wl = n1;
    s->theta_s = n2;
    s->theta_m = th;
    s->te = te;
    s->k++;
}

void mech_step(mech_state_t *s, double ia, double tl)
{
    mech_step_te(s, MECH_KT * ia, tl);
}
