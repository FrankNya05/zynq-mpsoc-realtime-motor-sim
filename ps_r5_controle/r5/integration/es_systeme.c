/* es_systeme.c — voir es_systeme.h */
#include "es_systeme.h"
#include "xil_io.h"
#include "xil_mpu.h"
#include "xreg_cortexr5.h"
#include "xstatus.h"

#define MEM ((volatile memoire_partagee_t *)MEM_PARTAGEE_BASE)

int es_init(void)
{
    /* Par défaut, le R5 met toute la DDR en cache : sans cette région, on lirait des vitesses
     * périmées et l'A53 ne verrait pas notre rapport. Région de 64 Ko non cacheable, partagée. */
    u32 st = Xil_SetMPURegion(MEM_PARTAGEE_BASE, MEM_PARTAGEE_TAILLE,
                              NORM_SHARED_NCACHE | PRIV_RW_USER_RW);
    return (st == XST_SUCCESS) ? XST_SUCCESS : XST_FAILURE;
}

/* Valeur 48 bits signée, 32 bits après la virgule, répartie sur deux registres (docs/interfaces.md) */
static float lire_q16_32(u32 decalage_bas, u32 decalage_haut)
{
    u32 bas  = Xil_In32(FPGA_BASE + decalage_bas);
    u32 haut = Xil_In32(FPGA_BASE + decalage_haut);   /* déjà étendu en signe sur 32 bits */
    s64 brut = (s64)(((u64)haut << 32) | (u64)bas);
    return (float)brut / 4294967296.0f;                 /* / 2^32 */
}

float es_lire_ia(void)     { return lire_q16_32(REG_IA_BAS, REG_IA_HAUT); }
float es_lire_il_neg(void) { return lire_q16_32(REG_IL_BAS, REG_IL_HAUT); }
u32   es_lire_num_pas(void) { return Xil_In32(FPGA_BASE + REG_NUM_PAS); }

void es_ecrire_rapport(u8 rapport)
{
    Xil_Out32(FPGA_BASE + REG_RAPPORT, (u32)rapport);
    MEM->rapport = (u32)rapport;              /* copie pour le R5 cœur 1 (affichage) */
}

void es_lire_vitesses(float *omega_m, float *omega_L)
{
    /* Règle de docs/interfaces.md : relire si l'A53 a changé de pas pendant la lecture.
     * Limité à 3 essais pour ne jamais bloquer l'interruption. */
    for (int essai = 0; essai < 3; essai++) {
        u32 n1 = MEM->num_pas;
        *omega_m = MEM->omega_m_rad_s;
        *omega_L = MEM->omega_L_rad_s;
        if (MEM->num_pas == n1) {
            return;
        }
    }
}

u32   es_lire_num_pas_a53(void)        { return MEM->num_pas; }
u32   es_lire_compteur_consignes(void) { return MEM->compteur_consignes; }
float es_lire_consigne(void)           { return MEM->consigne_omega_L_rad_s; }
