/*
 * controle.h — Commande en cascade du moteur (traduction du sous-système Controleur_R5).
 *
 * Code portable : aucune dépendance au matériel. L'application R5 lit les mesures,
 * appelle controle_pas() toutes les TS_COURANT secondes et écrit le rapport cyclique.
 */
#ifndef CONTROLE_H
#define CONTROLE_H

#include <stdint.h>
#include "pi.h"

/* Mesures reçues par le R5 à chaque pas de la boucle de courant */
typedef struct {
    float omega_L_ref;  /* consigne de vitesse de la charge [rad/s]                    */
    float omega_L;      /* vitesse de la charge [rad/s]       (mémoire partagée, A53)  */
    float omega_m;      /* vitesse du rotor [rad/s]           (mémoire partagée, A53)  */
    float i_a;          /* courant d'induit [A]               (registre FPGA)          */
    float i_L_neg;      /* courant de l'inductance du buck, signe inversé : -i_Lb [A]
                           (convention du modèle du buck et de la sortie x_il_neg du FPGA) */
} mesures_t;

typedef struct {
    pi_t  pi_vitesse;
    pi_t  pi_courant;
    float ka;           /* gain d'amortissement actif [ohm]                 */
    int   compteur;     /* compte les pas de courant entre deux pas de vitesse */
    float i_a_ref;      /* courant demandé par la boucle de vitesse [A]     */
} controle_t;

/* Initialise les deux PI et l'état interne (départ moteur à l'arrêt). */
void controle_init(controle_t *c);

/* Un pas de la boucle de courant : renvoie le rapport cyclique d, entre 0 et 1.
 * La boucle de vitesse est calculée en plus un appel sur N_VITESSE. */
float controle_pas(controle_t *c, const mesures_t *m);

/* Conversion du rapport cyclique au format du registre RAPPORT du FPGA (0 à 250). */
uint8_t controle_rapport_registre(float d);

#endif
