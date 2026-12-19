/* controle.c — voir controle.h. Chaque étape correspond à un bloc de Controleur_R5. */
#include <math.h>
#include "controle.h"
#include "controle_params.h"

void controle_init(controle_t *c)
{
    /* PI de vitesse : sortie = couple demandé, bornée entre 0 et TE_MAX (le buck ne peut pas freiner) */
    pi_init(&c->pi_vitesse, KP_W, KI_W, N_VITESSE * TS_COURANT,
            0.0f, TE_MAX, -INFINITY, T_RES_NOM);

    /* PI de courant : sortie = tension, non bornée ici (d est borné plus loin) ; intégrateur >= 0 (énoncé) */
    pi_init(&c->pi_courant, KP_I, KI_I, TS_COURANT,
            -INFINITY, INFINITY, INTEG_MIN_COURANT, V_ARRET);

    c->ka = KA;
    c->compteur = 0;
    c->i_a_ref = I_ARRET;
}

float controle_pas(controle_t *c, const mesures_t *m)
{
    /* Boucle de vitesse, un pas sur N_VITESSE (Sum_w -> PI_Vitesse -> 1/ke) */
    if (c->compteur == 0) {
        float couple_ref = pi_calcul(&c->pi_vitesse, m->omega_L_ref - m->omega_L);
        c->i_a_ref = couple_ref / KE;
    }
    c->compteur = (c->compteur + 1) % N_VITESSE;

    /* Boucle de courant (Sum_i -> PI_Courant) */
    float v = pi_calcul(&c->pi_courant, c->i_a_ref - m->i_a);

    /* Amortissement actif : i_Lb = -i_L_neg ; on retire Ka·(i_Lb - i_a) */
    float i_Lb = -m->i_L_neg;
    v -= c->ka * (i_Lb - m->i_a);

    /* Compensation de la f.c.é.m. */
    v += KE * m->omega_m;

    /* Tension -> rapport cyclique, borné entre 0 et 1 */
    float d = v / VDC;
    if (d > 1.0f) d = 1.0f;
    if (d < 0.0f) d = 0.0f;
    return d;
}

uint8_t controle_rapport_registre(float d)
{
    return (uint8_t)(d * 250.0f + 0.5f);   /* arrondi au plus proche : pas de 0,4 % */
}
