/*
 * test_axi.c - Projet GEI1093 - Premier essai sur carte de la liaison FPGA <-> A53
 *
 * Programme bare-metal (standalone) pour le Cortex-A53 0, a lancer avec le
 * bitstream de carte_axi_buck.xsa (bloc buck_axi a 0x8000_0000).
 *
 * Essais, dans l'ordre :
 *   E1  Registres au repos : modele a zero (rapport 0, e 0 depuis le reset)
 *   E2  NUM_PAS avance de 100 par ms (top_10us toutes les 10 us), par scrutation
 *   E3  Interruptions 121 (top_10us) et 122 (top_mli) en front montant, pendant 1 s :
 *       aucun top perdu, NUM_PAS multiple de 5 a chaque 122, ecart entre deux 121
 *   E4  Duree d'une lecture AXI-Lite (moyenne sur 1000 lectures de NUM_PAS)
 *   E5  RAPPORT = 125 ecrit juste apres un top_mli : application au top_mli suivant,
 *       puis IA et IL captures a k = 1, 2, 5, 10, 40, 80 pas de 10 us
 *       (valeurs brutes affichees, a comparer au modele en entiers)
 *   E6  Relecture de E (e = -12,5 V) : extension de signe des mots de 32 bits
 *
 * Les resultats s'affichent sur le terminal serie (115200 bauds).
 */
#include <stdio.h>
#include <stdint.h>
#include "platform.h"
#include "xparameters.h"
#include "xil_io.h"
#include "xil_exception.h"
#include "xscugic.h"
#include "xtime_l.h"

/* ------------------------------------------------------------------------- */
/* Registres du FPGA (docs/interfaces.md)                                      */
/* ------------------------------------------------------------------------- */
#define BASE          XPAR_BUCK_AXI_0_BASEADDR     /* 0x80000000 */
#define R_IA_BAS      0x00U
#define R_IA_HAUT     0x04U
#define R_E_BAS       0x08U
#define R_E_HAUT      0x0CU
#define R_RAPPORT     0x10U
#define R_NUM_PAS     0x14U
#define R_IL_BAS      0x18U
#define R_IL_HAUT     0x1CU

#define LIRE(r)       Xil_In32(BASE + (r))
#define ECRIRE(r, v)  Xil_Out32(BASE + (r), (v))

#define IRQ_10US      XPS_FPGA0_INT_ID             /* 121 : pl_ps_irq0[0] = top_10us */
#define IRQ_MLI       XPS_FPGA1_INT_ID             /* 122 : pl_ps_irq0[1] = top_mli  */
#define FRONT_MONTANT 0x3U
#define PRIORITE      0xA0U

static XScuGic gic;
static int nb_echecs = 0;

/* Q16.32 en deux mots de 32 bits -> double */
static double q16_32(uint32_t bas, uint32_t haut)
{
    int64_t v = (int64_t)(((uint64_t)haut << 32) | (uint64_t)bas);
    return (double)v / 4294967296.0;
}

static double ticks_vers_us(XTime t)
{
    return (double)t * 1e6 / (double)COUNTS_PER_SECOND;
}

static void attendre_us(uint64_t us)
{
    XTime t0, t;
    XTime_GetTime(&t0);
    do { XTime_GetTime(&t); } while ((t - t0) < (XTime)(us * COUNTS_PER_SECOND / 1000000U));
}

static void verifier(int ok, const char *texte)
{
    printf("  [%s] %s\r\n", ok ? " OK  " : "ECHEC", texte);
    if (!ok) nb_echecs++;
}

/* ------------------------------------------------------------------------- */
/* Interruptions                                                               */
/* ------------------------------------------------------------------------- */
static volatile uint32_t n_irq10 = 0, n_irqmli = 0;
static volatile uint32_t np_prec = 0, n_sauts = 0, n_mli_pas_mult5 = 0;
static volatile XTime    t_prec = 0, dt_min = (XTime)-1, dt_max = 0;

/* Essai E5 : ecriture de RAPPORT synchronisee sur le top_mli, captures */
#define NB_ECH 6
static const uint32_t k_ech[NB_ECH] = {1, 2, 5, 10, 40, 80};
static volatile int      e5_demande = 0;      /* 1 : ecrire RAPPORT au prochain 122 */
static volatile int      e5_actif   = 0;      /* 1 : captures en cours              */
static volatile uint32_t e5_n_app   = 0;      /* NUM_PAS du top_mli d'application  */
static volatile int      e5_idx     = 0;
static volatile uint32_t ech_np[NB_ECH], ech_ia_b[NB_ECH], ech_ia_h[NB_ECH];
static volatile uint32_t ech_il_b[NB_ECH], ech_il_h[NB_ECH];
static volatile int      e5_rate    = 0;      /* capture manquee                    */

static void isr_10us(void *ref)
{
    (void)ref;
    XTime t;
    XTime_GetTime(&t);
    uint32_t np = LIRE(R_NUM_PAS);

    if (n_irq10 > 0) {
        XTime dt = t - t_prec;
        if (dt < dt_min) dt_min = dt;
        if (dt > dt_max) dt_max = dt;
        if (np != np_prec + 1U) n_sauts++;
    }
    t_prec  = t;
    np_prec = np;
    n_irq10++;

    if (e5_actif && e5_idx < NB_ECH) {
        uint32_t cible = e5_n_app + k_ech[e5_idx];
        if (np == cible) {
            ech_np[e5_idx]   = np;
            ech_ia_b[e5_idx] = LIRE(R_IA_BAS);
            ech_ia_h[e5_idx] = LIRE(R_IA_HAUT);
            ech_il_b[e5_idx] = LIRE(R_IL_BAS);
            ech_il_h[e5_idx] = LIRE(R_IL_HAUT);
            e5_idx++;
        } else if (np > cible) {
            e5_rate = 1;
            e5_idx++;
        }
    }
}

static void isr_mli(void *ref)
{
    (void)ref;
    uint32_t np = LIRE(R_NUM_PAS);
    if ((np % 5U) == 0U) n_mli_pas_mult5++;
    n_irqmli++;

    if (e5_demande) {
        /* Ecrit juste apres ce top_mli : sera applique au top_mli suivant */
        ECRIRE(R_RAPPORT, 125U);
        e5_n_app   = np + 5U;
        e5_demande = 0;
        e5_actif   = 1;
    }
}

static int init_interruptions(void)
{
    XScuGic_Config *cfg = XScuGic_LookupConfig(XPAR_SCUGIC_SINGLE_DEVICE_ID);
    if (cfg == NULL) return -1;
    if (XScuGic_CfgInitialize(&gic, cfg, cfg->CpuBaseAddress) != XST_SUCCESS) return -2;

    Xil_ExceptionInit();
    Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_INT,
                                 (Xil_ExceptionHandler)XScuGic_InterruptHandler, &gic);

    /* Impulsions de 10 ns : il faut le front montant, pas le niveau */
    XScuGic_SetPriorityTriggerType(&gic, IRQ_10US, PRIORITE, FRONT_MONTANT);
    XScuGic_SetPriorityTriggerType(&gic, IRQ_MLI,  PRIORITE, FRONT_MONTANT);

    if (XScuGic_Connect(&gic, IRQ_10US, isr_10us, NULL) != XST_SUCCESS) return -3;
    if (XScuGic_Connect(&gic, IRQ_MLI,  isr_mli,  NULL) != XST_SUCCESS) return -4;
    XScuGic_Enable(&gic, IRQ_10US);
    XScuGic_Enable(&gic, IRQ_MLI);
    Xil_ExceptionEnable();
    return 0;
}

/* ------------------------------------------------------------------------- */
int main(void)
{
    init_platform();
    printf("\r\n=== test_axi : liaison FPGA <-> A53 (buck_axi a 0x%08X) ===\r\n",
           (unsigned)BASE);

    /* ---------------------------------------------------------------- E1 */
    printf("\r\nE1 - Registres au repos\r\n");
    uint32_t ia_b = LIRE(R_IA_BAS), ia_h = LIRE(R_IA_HAUT);
    uint32_t il_b = LIRE(R_IL_BAS), il_h = LIRE(R_IL_HAUT);
    printf("  NUM_PAS = %lu  RAPPORT = %lu\r\n",
           (unsigned long)LIRE(R_NUM_PAS), (unsigned long)LIRE(R_RAPPORT));
    printf("  IA = 0x%08lX_%08lX (%.9f A)   IL = 0x%08lX_%08lX (%.9f A)\r\n",
           (unsigned long)ia_h, (unsigned long)ia_b, q16_32(ia_b, ia_h),
           (unsigned long)il_h, (unsigned long)il_b, q16_32(il_b, il_h));
    verifier(ia_b == 0 && ia_h == 0 && il_b == 0 && il_h == 0,
             "IA et IL nuls (modele a zero depuis le reset)");
    verifier(LIRE(R_RAPPORT) == 0, "RAPPORT nul apres le reset");

    /* ---------------------------------------------------------------- E2 */
    printf("\r\nE2 - NUM_PAS par scrutation sur 10 ms\r\n");
    XTime t0, t1;
    uint32_t np0 = LIRE(R_NUM_PAS);
    XTime_GetTime(&t0);
    attendre_us(10000);
    uint32_t np1 = LIRE(R_NUM_PAS);
    XTime_GetTime(&t1);
    double duree_us = ticks_vers_us(t1 - t0);
    printf("  NUM_PAS : %lu -> %lu, soit %lu pas en %.1f us\r\n",
           (unsigned long)np0, (unsigned long)np1, (unsigned long)(np1 - np0), duree_us);
    double attendu = duree_us / 10.0;
    verifier((double)(np1 - np0) > attendu - 2.0 && (double)(np1 - np0) < attendu + 2.0,
             "un pas toutes les 10 us (a 1 pas pres)");

    /* ---------------------------------------------------------------- E3 */
    printf("\r\nE3 - Interruptions 121 et 122 pendant 1 s\r\n");
    int r = init_interruptions();
    verifier(r == 0, "initialisation du GIC (front montant sur 121 et 122)");
    attendre_us(1000);                         /* laisse passer quelques tops      */
    uint32_t a10 = n_irq10, amli = n_irqmli, amult = n_mli_pas_mult5, asauts = n_sauts;
    uint32_t anp = LIRE(R_NUM_PAS);
    dt_min = (XTime)-1; dt_max = 0;
    attendre_us(1000000);
    uint32_t b10 = n_irq10, bmli = n_irqmli, bmult = n_mli_pas_mult5, bsauts = n_sauts;
    uint32_t bnp = LIRE(R_NUM_PAS);
    uint32_t d10 = b10 - a10, dmli = bmli - amli, dnp = bnp - anp;
    printf("  NUM_PAS a avance de %lu ; interruptions 121 : %lu ; 122 : %lu\r\n",
           (unsigned long)dnp, (unsigned long)d10, (unsigned long)dmli);
    printf("  Ecart entre deux 121 : min %.3f us, max %.3f us\r\n",
           ticks_vers_us(dt_min), ticks_vers_us(dt_max));
    verifier(d10 + 1U >= dnp && d10 <= dnp + 1U, "autant d'interruptions 121 que de pas (a 1 pres)");
    verifier(bsauts == asauts, "aucun saut de NUM_PAS entre deux 121 (aucun top perdu)");
    verifier(dmli + 1U >= dnp / 5U && dmli <= dnp / 5U + 1U, "une interruption 122 tous les 5 pas");
    verifier(bmult - amult == dmli, "NUM_PAS multiple de 5 a chaque 122");

    /* ---------------------------------------------------------------- E4 */
    printf("\r\nE4 - Duree d'une lecture AXI-Lite\r\n");
    volatile uint32_t poubelle = 0;
    Xil_ExceptionDisable();
    XTime_GetTime(&t0);
    for (int i = 0; i < 1000; i++) poubelle += LIRE(R_NUM_PAS);
    XTime_GetTime(&t1);
    Xil_ExceptionEnable();
    (void)poubelle;
    printf("  1000 lectures de NUM_PAS : %.3f us, soit %.1f ns par lecture\r\n",
           ticks_vers_us(t1 - t0), ticks_vers_us(t1 - t0) * 1000.0 / 1000.0);

    /* ---------------------------------------------------------------- E5 */
    printf("\r\nE5 - RAPPORT = 125, application et captures\r\n");
    e5_demande = 1;
    attendre_us(2000);                         /* 80 pas = 800 us, large marge */
    verifier(LIRE(R_RAPPORT) == 125, "relecture de RAPPORT = 125");
    verifier(e5_actif && e5_idx == NB_ECH && !e5_rate, "6 captures faites aux bons pas");
    verifier((e5_n_app % 5U) == 0U, "application au top_mli (NUM_PAS multiple de 5)");
    printf("  RAPPORT applique au top_mli NUM_PAS = %lu\r\n", (unsigned long)e5_n_app);
    printf("    k   NUM_PAS       IA brut (haut_bas)        ia [A]        IL brut (haut_bas)      -iL [A]\r\n");
    for (int i = 0; i < NB_ECH; i++) {
        printf("  %3lu  %8lu  0x%08lX_%08lX  %12.6f  0x%08lX_%08lX  %12.6f\r\n",
               (unsigned long)k_ech[i], (unsigned long)ech_np[i],
               (unsigned long)ech_ia_h[i], (unsigned long)ech_ia_b[i],
               q16_32(ech_ia_b[i], ech_ia_h[i]),
               (unsigned long)ech_il_h[i], (unsigned long)ech_il_b[i],
               q16_32(ech_il_b[i], ech_il_h[i]));
    }
    verifier(q16_32(ech_il_b[NB_ECH - 1], ech_il_h[NB_ECH - 1]) < 0.0,
             "-iL negatif apres l'echelon (iL > 0)");

    /* ---------------------------------------------------------------- E6 */
    printf("\r\nE6 - Relecture de E (e = -12,5 V)\r\n");
    ECRIRE(R_E_BAS,  0x80000000U);
    ECRIRE(R_E_HAUT, 0xFFFFFFF3U);
    uint32_t eb = LIRE(R_E_BAS), eh = LIRE(R_E_HAUT);
    printf("  E = 0x%08lX_%08lX (%.6f V)\r\n", (unsigned long)eh, (unsigned long)eb, q16_32(eb, eh));
    verifier(eb == 0x80000000U && eh == 0xFFFFFFF3U, "E_BAS / E_HAUT relus avec le signe");
    ECRIRE(R_E_BAS, 0U);                       /* retour a e = 0 */
    ECRIRE(R_E_HAUT, 0U);

    /* ------------------------------------------------------------- Bilan */
    printf("\r\n=== BILAN : %d echec(s) ===\r\n", nb_echecs);
    cleanup_platform();
    return 0;
}
