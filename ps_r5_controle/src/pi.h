/*
 * pi.h — Régulateur PI discret (forme parallèle, intégration Forward Euler).
 *
 * Reproduit le bloc « Discrete PID Controller » de Simulink utilisé dans Controleur_R5 :
 *     u(k)   = Kp·e(k) + I(k)
 *     I(k+1) = I(k) + Ki·Ts·e(k)
 * avec saturation de la sortie et anti-windup par « clamping » (intégrateur gelé
 * quand la sortie est saturée et que l'erreur pousse plus loin dans la saturation).
 */
#ifndef PI_H
#define PI_H

typedef struct {
    float kp;          /* gain proportionnel                                   */
    float ki;          /* gain intégral [1/s]                                  */
    float ts;          /* période d'échantillonnage [s]                        */
    float sortie_min;  /* bornes de la sortie (-INFINITY / +INFINITY = aucune) */
    float sortie_max;
    float integ_min;   /* borne basse de l'intégrateur (-INFINITY = aucune)    */
    float integ;       /* état : valeur de l'intégrateur I(k)                  */
} pi_t;

/* Initialise le régulateur ; integ_init = valeur de départ de l'intégrateur. */
void pi_init(pi_t *pi, float kp, float ki, float ts,
             float sortie_min, float sortie_max, float integ_min, float integ_init);

/* Calcule la sortie pour l'erreur e(k), puis met à jour l'intégrateur. */
float pi_calcul(pi_t *pi, float erreur);

#endif
