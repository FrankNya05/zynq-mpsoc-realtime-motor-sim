/**
 * @file  memoire_partagee.c
 * @brief Accès du R5 cœur 1 à la mémoire partagée (voir memoire_partagee.h).
 */
#include "memoire_partagee.h"
#include "xil_mpu.h"
#include "xreg_cortexr5.h"
#include "xpseudo_asm.h"            /* dmb() */
#include "xstatus.h"

#define MEMP ((memoire_partagee_t *)MEM_PARTAGEE_BASE)

int memp_init(void)
{
    /* Le BSP du R5 met toute la DDR en cache. Sans cette région, le R5 cœur 1 lirait des
     * vitesses périmées (copie en cache) et l'A53 ne verrait pas les consignes qu'on écrit.
     * Même réglage que es_init() du R5 cœur 0. */
    u32 st = Xil_SetMPURegion(MEM_PARTAGEE_BASE, MEM_PARTAGEE_TAILLE,
                              NORM_SHARED_NCACHE | PRIV_RW_USER_RW);
    return (st == XST_SUCCESS) ? 0 : -1;
}

int memp_lire_echantillon(echantillon_t *e)
{
    /* L'A53 écrit i_a, omega_m, omega_L, puis dmb, puis num_pas.
     * On lit num_pas avant et après : s'il n'a pas changé, les 3 valeurs sont du même pas.
     * 3 essais au plus pour ne jamais bloquer la tâche (un pas dure 10 us). */
    for (int essai = 1; essai <= 3; essai++) {
        u32 n1 = MEMP->num_pas;
        dmb();
        e->i_a_A         = MEMP->i_a_A;
        e->omega_m_rad_s = MEMP->omega_m_rad_s;
        e->omega_L_rad_s = MEMP->omega_L_rad_s;
        dmb();
        u32 n2 = MEMP->num_pas;
        if (n1 == n2) {
            e->num_pas = n1;
            return essai;
        }
    }
    return 0;
}

u32 memp_lire_rapport(void)            { return MEMP->rapport; }
u32 memp_lire_compteur_consignes(void) { return MEMP->compteur_consignes; }

void memp_ecrire_consignes(float omega_L_rad_s, float couple_N_m)
{
    /* Ordre imposé : les valeurs, une barrière, puis le compteur. Le R5 cœur 0 et l'A53 ne
     * lisent les valeurs que lorsqu'ils voient le compteur changer : ils lisent donc toujours
     * des valeurs complètes. Nous sommes le seul écrivain du compteur : pas de conflit. */
    MEMP->consigne_omega_L_rad_s = omega_L_rad_s;
    MEMP->couple_resistif_N_m    = couple_N_m;
    dmb();
    MEMP->compteur_consignes = MEMP->compteur_consignes + 1U;
    dmb();
}
