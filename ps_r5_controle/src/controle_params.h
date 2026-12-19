/*
 * controle_params.h — Paramètres de la commande, recopiés de
 * matlab/asservissement/parametres_asservissement.m (option_courant = 'B1').
 * Toute modification doit être faite aux deux endroits.
 */
#ifndef CONTROLE_PARAMS_H
#define CONTROLE_PARAMS_H

#include <math.h>

/* Moteur et convertisseur */
#define KE          0.3f        /* constante de f.c.é.m. et de couple [V·s/rad] = [N·m/A] */
#define R_INDUIT    0.00908f    /* résistance d'induit [ohm]                               */
#define VDC         100.0f      /* tension du bus continu [V]                              */

/* Cadences */
#define TS_COURANT  50e-6f      /* période de la boucle de courant [s] (une période MLI)   */
#define N_VITESSE   20          /* boucle de vitesse toutes les 20 boucles de courant (1 ms) */

/* Boucle de courant : PI + amortissement actif (option B1) */
#define KP_I        0.26f       /* [V/A]      */
#define KI_I        10.0f       /* [V/(A·s)]  */
#define KA          0.30f       /* [ohm] ; KA = 0 donne l'option A (sans amortissement actif) */

/* Borne basse de l'intégrateur du PI de courant : 0, exigence de l'énoncé.
 * Le bloc PI_Courant de Simulink n'a pas cette borne. Pour le banc d'essai seulement,
 * compiler avec -DSANS_BORNE_INTEGRATEUR donne le même régulateur que Simulink. */
#ifdef SANS_BORNE_INTEGRATEUR
#define INTEG_MIN_COURANT (-INFINITY)
#else
#define INTEG_MIN_COURANT 0.0f
#endif

/* Boucle de vitesse */
#define KP_W        1.57f       /* [N·m·s/rad] */
#define KI_W        0.5315f     /* [N·m/rad]   */
#define I_MAX       50.0f       /* limite du courant demandé [A]      */
#define TE_MAX      (KE * I_MAX) /* couple maximal demandé [N·m]      */

/* Conditions initiales : moteur à l'arrêt, maintenu contre le couple résistif nominal */
#define T_RES_NOM   5.0f                         /* [N·m]                              */
#define I_ARRET     (T_RES_NOM / KE)             /* courant de maintien [A]            */
#define V_ARRET     (R_INDUIT * I_ARRET)         /* tension de maintien [V]            */

#endif
