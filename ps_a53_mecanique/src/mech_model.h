/*
 * GEI-1093 - Projet de session - Partie 1.2 : modele mecanique (ARM Cortex-A53)
 *
 * Modele mecanique a deux masses (rotor Jm, arbre Ks/Bml, charge JL), discretise
 * par Tustin a Ts = 10 us. Code C portable : aucune dependance Xilinx, il compile
 * tel quel sur le PC (tests) et sur le Cortex-A53 (Vitis, standalone).
 *
 * Etat  x = [ wm ; wL ; theta_s ]  (rad/s, rad/s, rad)   theta_s = theta_m - theta_L
 * Entree u = [ Te ; TL ]           (N.m)                 Te = kt * ia
 *
 *   x(k+1) = Ad * x(k) + Bd * u(k)       -> 9 + 6 = 15 multiplications-additions
 */
#ifndef MECH_MODEL_H
#define MECH_MODEL_H

#include <stdint.h>

/* Ou le couple resistif TL est-il applique ?
 *   1 : sur la charge JL  (enonce : figure 3 et sect. 3.2)  <- retenu
 *   0 : sur le rotor Jm   (modele Simulink fourni : constante 5 N.m dans la somme du rotor)
 * La validation contre Simulink doit utiliser le meme choix des deux cotes
 * (voir ps_a53_mecanique/README.md). */
#ifndef MECH_TL_ON_LOAD
#define MECH_TL_ON_LOAD 1
#endif

#define MECH_TL_DEFAULT_NM   (5.0)        /* couple resistif de base (enonce)        */
#define MECH_TWO_PI          (6.283185307179586)

typedef struct {
    double   wm;        /* vitesse du rotor (rad/s)                               */
    double   wl;        /* vitesse de la charge (rad/s)                           */
    double   theta_s;   /* torsion de l'arbre theta_m - theta_L (rad)             */
    double   theta_m;   /* position du rotor, modulo 2*pi (affichage seulement)   */
    double   te;        /* dernier couple electromagnetique applique (N.m)        */
    uint64_t k;         /* numero du pas                                          */
} mech_state_t;

/* Remet le modele au repos (vitesses, torsion et position a 0). */
void mech_init(mech_state_t *s);

/* Un pas de calcul de 10 us.
 *   ia : courant d'induit recu du FPGA (A)
 *   tl : couple resistif (N.m), recu du R5 (5 N.m par defaut)          */
void mech_step(mech_state_t *s, double ia, double tl);

/* Variante : couple electromagnetique deja calcule (tests unitaires). */
void mech_step_te(mech_state_t *s, double te, double tl);

#endif /* MECH_MODEL_H */
