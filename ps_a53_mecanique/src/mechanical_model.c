
#include "mechanical_model.h"
#include "mechanical_matrices.h"

/* Vecteur des états internes du modèle discret */
static double x[NB_ETATS];

/* Initialisation du modèle mécanique */
void Mechanical_Init(double ia_initial,
                     double TL_initial)
{
    double u[NB_ENTREES];

    /* Calcul du couple électromagnétique initial */
    u[0] = KT_MEC * ia_initial;

    /* Couple résistif initial */
    u[1] = TL_initial;

    /*
     * Initialisation des états internes de Tustin.
     * Les trois variables physiques initiales sont nulles.
     *
     * x(0) = -Ts/2 * Bm * u(0)
     *
     * Cette expression correspond à notre modèle
     * continu avec Cm = I et Dm = 0.
     */

    x[0] = -0.5 * TS_MEC * u[0] / 0.014;

    x[1] =  0.5 * TS_MEC * u[1] / 0.05;

    x[2] = 0.0;
}


/* Calcul d'un pas de simulation mécanique */
void Mechanical_Step(double ia,
                     double TL,
                     MechanicalOutputs *outputs)
{
    double u[NB_ENTREES];

    double y[NB_SORTIES];

    double x_next[NB_ETATS];

    int i;
    int j;

    /* 1. Construction du vecteur des entrées */

    u[0] = KT_MEC * ia;

    u[1] = TL;


    /* 2. Calcul des sorties physiques */
    /* y(k) = Cmd*x(k) + Dmd*u(k) */

    for (i = 0; i < NB_SORTIES; i++)
    {
        y[i] = 0.0;

        for (j = 0; j < NB_ETATS; j++)
        {
            y[i] += Cmd[i][j] * x[j];
        }

        for (j = 0; j < NB_ENTREES; j++)
        {
            y[i] += Dmd[i][j] * u[j];
        }
    }


    /* 3. Calcul des nouveaux états internes */
    /* x(k+1) = Amd*x(k) + Bmd*u(k) */

    for (i = 0; i < NB_ETATS; i++)
    {
        x_next[i] = 0.0;

        for (j = 0; j < NB_ETATS; j++)
        {
            x_next[i] += Amd[i][j] * x[j];
        }

        for (j = 0; j < NB_ENTREES; j++)
        {
            x_next[i] += Bmd[i][j] * u[j];
        }
    }


    /* 4. Mise à jour des états internes */

    for (i = 0; i < NB_ETATS; i++)
    {
        x[i] = x_next[i];
    }


    /* 5. Transmission des sorties physiques */

    outputs->wm = y[0];

    outputs->wl = y[1];

    outputs->theta_s = y[2];

    /* Calcul de la force contre-electromotrice */
    outputs->e = KE_MEC * outputs->wm;
}
