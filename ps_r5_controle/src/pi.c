/* pi.c — voir pi.h */
#include "pi.h"

static float signe(float x) { return (x > 0.0f) - (x < 0.0f); }

void pi_init(pi_t *pi, float kp, float ki, float ts,
             float sortie_min, float sortie_max, float integ_min, float integ_init)
{
    pi->kp = kp;
    pi->ki = ki;
    pi->ts = ts;
    pi->sortie_min = sortie_min;
    pi->sortie_max = sortie_max;
    pi->integ_min = integ_min;
    pi->integ = integ_init;
}

float pi_calcul(pi_t *pi, float erreur)
{
    /* 1. Sortie avant saturation, avec l'intégrateur de l'instant k */
    float u = pi->kp * erreur + pi->integ;

    /* 2. Saturation de la sortie */
    float u_sat = u;
    if (u_sat > pi->sortie_max) u_sat = pi->sortie_max;
    if (u_sat < pi->sortie_min) u_sat = pi->sortie_min;

    /* 3. Anti-windup (même règle que Simulink) : on gèle l'intégrateur si la sortie
     *    est saturée ET si l'erreur est du même signe que la sortie non saturée,
     *    c'est-à-dire si intégrer enfoncerait encore plus dans la saturation. */
    int gele = (u != u_sat) && (signe(pi->ki * erreur) == signe(u));

    /* 4. Mise à jour de l'intégrateur pour l'instant k+1 (Forward Euler) */
    if (!gele) {
        pi->integ += pi->ki * pi->ts * erreur;
        if (pi->integ < pi->integ_min) pi->integ = pi->integ_min;   /* intégrateur >= 0 (énoncé) */
    }
    return u_sat;
}
