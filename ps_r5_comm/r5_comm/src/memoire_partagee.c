/**
 * @file  memoire_partagee.c
 * @brief Accès du R5 cœur 1 à la mémoire partagée (voir memoire_partagee.h).
 */
#include "memoire_partagee.h"
#include "xil_mpu.h"
#include "xreg_cortexr5.h"
#include "xpseudo_asm.h"            /* dmb() */
#include "xstatus.h"

#define PARTAGEE ((memoire_partagee_t *)MEM_PARTAGEE_BASE)

int partage_init(void)
{
    /* Le BSP du R5 met toute la DDR en cache. Sans cette région, le R5 cœur 1 lirait des
     * vitesses périmées (copie en cache) et l'A53 ne verrait pas les consignes qu'on écrit.
     * Même réglage que es_init() du R5 cœur 0. */
    u32 st = Xil_SetMPURegion(MEM_PARTAGEE_BASE, MEM_PARTAGEE_TAILLE,
                              NORM_SHARED_NCACHE | PRIV_RW_USER_RW);
    return (st == XST_SUCCESS) ? 0 : -1;
}

int partage_lire_echantillon(echantillon_t *e)
{
    /* L'A53 écrit i_a, omega_m, omega_L, puis dmb, puis num_pas.
     * On lit num_pas avant et après : s'il n'a pas changé, les 3 valeurs sont du même pas.
     * 3 essais au plus pour ne jamais bloquer la tâche (un pas dure 10 us). */
    for (int essai = 1; essai <= 3; essai++) {
        u32 n1 = PARTAGEE->num_pas;
        dmb();
        e->i_a_A         = PARTAGEE->i_a_A;
        e->omega_m_rad_s = PARTAGEE->omega_m_rad_s;
        e->omega_L_rad_s = PARTAGEE->omega_L_rad_s;
        dmb();
        u32 n2 = PARTAGEE->num_pas;
        if (n1 == n2) {
            e->num_pas = n1;
            return essai;
        }
    }
    return 0;
}

u32 partage_lire_rapport(void)            { return PARTAGEE->rapport; }
u32 partage_lire_compteur_consignes(void) { return PARTAGEE->compteur_consignes; }

void partage_ecrire_consignes(float omega_L_rad_s, float couple_N_m)
{
    /* Ordre imposé : les valeurs, une barrière, puis le compteur. Le R5 cœur 0 et l'A53 ne
     * lisent les valeurs que lorsqu'ils voient le compteur changer : ils lisent donc toujours
     * des valeurs complètes. Nous sommes le seul écrivain du compteur : pas de conflit. */
    PARTAGEE->consigne_omega_L_rad_s = omega_L_rad_s;
    PARTAGEE->couple_resistif_N_m    = couple_N_m;
    dmb();
    PARTAGEE->compteur_consignes = PARTAGEE->compteur_consignes + 1U;
    dmb();
}
