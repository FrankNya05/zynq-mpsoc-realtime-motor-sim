/*
 * ps_a53_mecanique - Interfaces vues par le Cortex-A53
 *
 * Reprend TELLES QUELLES les valeurs de docs/interfaces.md (registres AXI-Lite
 * du FPGA, carte de la memoire partagee). Toute modification se fait d'abord
 * dans docs/interfaces.md, puis ici.
 *
 * Les valeurs marquees "a confirmer" dans docs/interfaces.md sont regroupees
 * en tete de fichier (#ifndef) pour etre ajustees sans toucher au reste.
 */
#ifndef INTERFACES_A53_H
#define INTERFACES_A53_H

#include <stdint.h>

/* ------------------------------------------------------------------------- */
/* A confirmer (block design Vivado, module fpga)                             */
/* ------------------------------------------------------------------------- */
#ifndef FPGA_BASE_ADDR
#define FPGA_BASE_ADDR     0xA0000000UL   /* XPAR_<IP>_S00_AXI_BASEADDR       */
#endif
#ifndef FPGA_IRQ_TOP_10US
#define FPGA_IRQ_TOP_10US  121U           /* pl_ps_irq0[0] = XPS_FPGA0_INT_ID  */
#endif

/* ------------------------------------------------------------------------- */
/* Registres AXI-Lite du FPGA (docs/interfaces.md, 32 bits chacun)            */
/* ------------------------------------------------------------------------- */
#define REG_IA_BAS    0x00U   /* lecture  : bits 31..0 de x_ia, figes au top_10us   */
#define REG_IA_HAUT   0x04U   /* lecture  : bits 47..32 de x_ia, etendus en signe    */
#define REG_E_BAS     0x08U   /* ecriture : bits 31..0 de e                          */
#define REG_E_HAUT    0x0CU   /* ecriture : bits 47..32 de e ; valide la valeur      */
#define REG_RAPPORT   0x10U   /* ecriture : rapport cyclique 0..250 (R5 coeur 0)     */
#define REG_NUM_PAS   0x14U   /* lecture  : compteur de pas de 10 us                 */

/* Format des etats du FPGA : 48 bits signe, 32 bits apres la virgule (Q16.32). */
#define FPGA_FRAC_BITS 32

/* Constante de f.c.e.m. : e = KE_V_S_RAD * omega_m (modele Simulink, ke = 0,3).
 * Repond au point "constante k a confirmer par a53" de docs/interfaces.md. */
#define KE_V_S_RAD     0.3

/* Q16.32 (deux mots de 32 bits) -> double */
static inline double q16_32_vers_double(uint32_t bas, uint32_t haut)
{
    int64_t v = (int64_t)(((uint64_t)haut << 32) | (uint64_t)bas);
    return (double)v / 4294967296.0;                 /* / 2^32 */
}

/* double -> Q16.32 sature sur 48 bits signes, en deux mots de 32 bits */
static inline void double_vers_q16_32(double x, uint32_t *bas, uint32_t *haut)
{
    const double max = 32767.999999999;              /* (2^47 - 1) / 2^32 */
    if (x >  max) x =  max;
    if (x < -max) x = -max;
    double s = x * 4294967296.0;
    int64_t v = (int64_t)(s >= 0.0 ? s + 0.5 : s - 0.5);   /* arrondi au plus proche */
    *bas  = (uint32_t)((uint64_t)v & 0xFFFFFFFFULL);
    *haut = (uint32_t)(((uint64_t)v >> 32) & 0xFFFFULL);   /* bits 47..32 */
}

/* ------------------------------------------------------------------------- */
/* Memoire partagee (docs/interfaces.md) : 0x0700_0000, 64 Ko, non cacheable   */
/* Un seul ecrivain par champ. L'A53 ecrit num_pas EN DERNIER.               */
/* ------------------------------------------------------------------------- */
#define MEM_PARTAGEE_ADDR   0x07000000UL
#define MEM_PARTAGEE_TAILLE 0x00010000UL

typedef struct {
    volatile uint32_t num_pas;                /* 0x00 A53 (recopie de NUM_PAS)  */
    volatile float    i_a_A;                  /* 0x04 A53                        */
    volatile float    omega_m_rad_s;          /* 0x08 A53                        */
    volatile float    omega_L_rad_s;          /* 0x0C A53                        */
    volatile uint32_t rapport;                /* 0x10 R5 coeur 0                 */
    volatile float    consigne_omega_L_rad_s; /* 0x14 R5 coeur 1                 */
    volatile float    couple_resistif_N_m;    /* 0x18 R5 coeur 1 -> lu par A53   */
    volatile uint32_t compteur_consignes;     /* 0x1C R5 coeur 1 -> lu par A53   */
} memoire_partagee_t;

#define MEM_PARTAGEE ((memoire_partagee_t *)MEM_PARTAGEE_ADDR)

/* Barriere memoire : l'autre coeur voit les ecritures dans l'ordre du code. */
#define DMB() __asm__ volatile("dmb sy" ::: "memory")

#endif /* INTERFACES_A53_H */
