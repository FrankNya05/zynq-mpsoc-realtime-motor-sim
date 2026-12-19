
#ifndef MECHANICAL_MODEL_H
#define MECHANICAL_MODEL_H

/* Structure contenant les sorties physiques */
typedef struct
{
    double wm;       /* Vitesse du rotor (rad/s) */
    double wl;       /* Vitesse de la charge (rad/s) */
    double theta_s;  /* Angle de torsion (rad) */
    double e;        /* Force contre-electromotrice (V) */

} MechanicalOutputs;

/* Initialisation du modèle mécanique */
void Mechanical_Init(double ia_initial,
                     double TL_initial);

/* Calcul d'un pas de simulation mécanique */
void Mechanical_Step(double ia,
                     double TL,
                     MechanicalOutputs *outputs);

#endif
