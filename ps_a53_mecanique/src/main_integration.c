/*
 * main_integration.c - GEI-1093, partie 1.2 : modele mecanique sur Cortex-A53,
 * branche sur le FPGA (bloc buck_axi de vivado/carte_axi_buck.xsa).
 *
 * Toutes les 10 us, sur l'interruption 121 (top_10us du FPGA) :
 *   1. lire IA_BAS puis IA_HAUT (i_a fige par le FPGA au top_10us) ;
 *   2. lire le couple resistif en memoire partagee s'il a change ;
 *   3. Mechanical_Step(ia, TL) : modele mecanique (fichiers mechanical_* inchanges) ;
 *   4. ecrire e = ke*omega_m dans E_BAS puis E_HAUT (applique au top_10us suivant) ;
 *   5. ecrire i_a, omega_m, omega_L puis num_pas en memoire partagee (0x0700_0000).
 * Valeurs des registres et de la memoire partagee : docs/interfaces.md.
 *
 * Modes (symbole de compilation) :
 *   (defaut)     TEST : l'A53 ecrit lui-meme RAPPORT = 125 (50 %), tourne 10 s,
 *                puis affiche les valeurs et le bilan de temps sur la console serie.
 *   MODE_EQUIPE  le rapport est ecrit par le R5 coeur 0 ; boucle sans fin, sans affichage.
 *                Demarrage synchronise sur le R5 : tant que RAPPORT (relu) vaut 0, la
 *                mecanique reste au repos (Mechanical_Step n'est pas appele, e = 0) ;
 *                num_pas et i_a sont publies normalement. Des la premiere valeur non
 *                nulle (premier calcul du R5), le modele est reinitialise au repos avec
 *                le i_a et le TL du moment, puis tourne ; RAPPORT n'est plus relu.
 *
 * Aucun affichage dans la boucle temps reel.
 */
#include <stdio.h>
#include <stdint.h>

#include "xparameters.h"
#include "xil_io.h"
#include "xil_exception.h"
#include "xil_mmu.h"
#include "xscugic.h"
#include "xstatus.h"
#include "xtime_l.h"

#include "mechanical_model.h"
/* Seules les constantes TL_INITIAL et KE_MEC servent ici : les matrices sont
 * utilisees par mechanical_model.c. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-const-variable"
#include "mechanical_matrices.h"
#pragma GCC diagnostic pop

/* ---------------------------------------------------------------------------
 * Registres du FPGA (docs/interfaces.md, valides sur carte le 2026-12-19)
 * ------------------------------------------------------------------------- */
#ifdef XPAR_BUCK_AXI_0_BASEADDR
#define BASE_FPGA     XPAR_BUCK_AXI_0_BASEADDR
#else
#define BASE_FPGA     0x80000000U
#endif
#define R_IA_BAS      0x00U
#define R_IA_HAUT     0x04U
#define R_E_BAS       0x08U
#define R_E_HAUT      0x0CU
#define R_RAPPORT     0x10U
#define R_NUM_PAS     0x14U
#define LIRE(r)       Xil_In32(BASE_FPGA + (r))
#define ECRIRE(r, v)  Xil_Out32(BASE_FPGA + (r), (v))

#define IRQ_TOP_10US  121U          /* pl_ps_irq0[0] = top_10us (XPS_FPGA0_INT_ID) */
#define FRONT_MONTANT 0x3U          /* impulsion de 10 ns : front montant */
#define PRIORITE      0xA0U

/* ---------------------------------------------------------------------------
 * Memoire partagee (docs/interfaces.md), non cacheable
 * ------------------------------------------------------------------------- */
typedef struct {
    volatile uint32_t num_pas;                 /* 0x00 ecrit par l'A53 (en dernier) */
    volatile float    i_a_A;                   /* 0x04 A53                          */
    volatile float    omega_m_rad_s;           /* 0x08 A53                          */
    volatile float    omega_L_rad_s;           /* 0x0C A53                          */
    volatile uint32_t rapport;                 /* 0x10 R5 coeur 0                   */
    volatile float    consigne_omega_L_rad_s;  /* 0x14 R5 coeur 1                   */
    volatile float    couple_resistif_N_m;     /* 0x18 R5 coeur 1                   */
    volatile uint32_t compteur_consignes;      /* 0x1C R5 coeur 1                   */
} memoire_partagee_t;

#define ADR_PARTAGEE  0x07000000U
#define PARTAGEE      ((memoire_partagee_t *)ADR_PARTAGEE)
#define DMB()         __asm__ volatile ("dmb sy" ::: "memory")
#define TL_MAX_N_M    50.0

/* ---------------------------------------------------------------------------
 * Essai
 * ------------------------------------------------------------------------- */
#define NB_PAS_TEST   1000000U      /* 10 s */
#define RAPPORT_TEST  125U          /* 50 % */
#define NB_INSTANTS   7
static const uint32_t k_instant[NB_INSTANTS] = {
    1000U, 10000U, 50000U, 100000U, 200000U, 500000U, NB_PAS_TEST - 1U };

/* ---------------------------------------------------------------------------
 * Conversions Q16.32 (48 bits signes, 32 bits apres la virgule)
 * ------------------------------------------------------------------------- */
static double q16_32_vers_double(uint32_t bas, uint32_t haut)
{
    int64_t v = (int64_t)(((uint64_t)haut << 32) | (uint64_t)bas);
    return (double)v / 4294967296.0;
}

static void double_vers_q16_32(double x, uint32_t *bas, uint32_t *haut)
{
    const double max = 140737488355327.0;      /* 2^47 - 1 */
    double s = x * 4294967296.0;
    if (s > max)  s = max;
    if (s < -max) s = -max;
    int64_t v = (int64_t)(s + (s >= 0.0 ? 0.5 : -0.5));
    *bas  = (uint32_t)((uint64_t)v & 0xFFFFFFFFULL);
    *haut = (uint32_t)(int32_t)(v >> 32);      /* bits 47..32, etendus en signe */
}

static double ticks_vers_us(XTime t)
{
    return (double)t * 1e6 / (double)COUNTS_PER_SECOND;
}

/* ---------------------------------------------------------------------------
 * Interruption top_10us : minimale (date et compte), le calcul est dans main()
 * ------------------------------------------------------------------------- */
static XScuGic gic;
static volatile uint32_t g_nb_tops = 0;
static volatile XTime    g_t_top   = 0;

static void isr_top_10us(void *ref)
{
    (void)ref;
    XTime t;
    XTime_GetTime(&t);
    g_t_top = t;
    g_nb_tops++;
}

static int init_interruption(void)
{
    XScuGic_Config *cfg = XScuGic_LookupConfig(XPAR_SCUGIC_SINGLE_DEVICE_ID);
    if (cfg == NULL) return -1;
    if (XScuGic_CfgInitialize(&gic, cfg, cfg->CpuBaseAddress) != XST_SUCCESS) return -2;
    Xil_ExceptionInit();
    Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_INT,
                                 (Xil_ExceptionHandler)XScuGic_InterruptHandler, &gic);
    XScuGic_SetPriorityTriggerType(&gic, IRQ_TOP_10US, PRIORITE, FRONT_MONTANT);
    if (XScuGic_Connect(&gic, IRQ_TOP_10US, isr_top_10us, NULL) != XST_SUCCESS) return -3;
    XScuGic_Enable(&gic, IRQ_TOP_10US);
    Xil_ExceptionEnable();
    return 0;
}

int main(void)
{
    MechanicalOutputs s = { 0.0, 0.0, 0.0, 0.0 };
    double ia = 0.0;
    double TL = TL_INITIAL;
    uint32_t e_bas = 0U, e_haut = 0U;

    /* Mesures */
    XTime duree_max = 0, duree_tot = 0, retard_max = 0, retard_tot = 0;
    uint32_t tops_manques = 0, sauts_num_pas = 0, depassements = 0, nb_pas = 0;
    uint32_t np_prec = 0;
    double ia_inst[NB_INSTANTS], wm_inst[NB_INSTANTS], wl_inst[NB_INSTANTS];
    double th_inst[NB_INSTANTS], e_inst[NB_INSTANTS];
    uint32_t np_inst[NB_INSTANTS];
    int i_inst = 0;

    /* 1. Memoire partagee non cacheable (bloc de 2 Mo a 0x0700_0000) */
    Xil_SetTlbAttributes(ADR_PARTAGEE, NORM_NONCACHE);
    PARTAGEE->i_a_A = 0.0f;
    PARTAGEE->omega_m_rad_s = 0.0f;
    PARTAGEE->omega_L_rad_s = 0.0f;
    DMB();
    PARTAGEE->num_pas = 0U;
    /* Le compteur peut contenir n'importe quoi a la mise sous tension :
     * seul un changement ulterieur est pris comme nouvelle consigne. */
    uint32_t cpt_consignes = PARTAGEE->compteur_consignes;

    printf("\r\n====================================\r\n");
#ifdef MODE_EQUIPE
    printf("A53 INTEGRATION FPGA - mode EQUIPE\r\n");
#else
    printf("A53 INTEGRATION FPGA - mode TEST (RAPPORT = %u, 10 s)\r\n", (unsigned)RAPPORT_TEST);
#endif
    printf("====================================\r\n");
    printf("Registres FPGA a 0x%08X ; NUM_PAS = %lu ; RAPPORT = %lu\r\n", (unsigned)BASE_FPGA,
           (unsigned long)LIRE(R_NUM_PAS), (unsigned long)LIRE(R_RAPPORT));

    /* 2. Modele mecanique et f.c.e.m. de depart */
    Mechanical_Init(0.0, TL);
    ECRIRE(R_E_BAS, 0U);
    ECRIRE(R_E_HAUT, 0U);
#ifndef MODE_EQUIPE
    ECRIRE(R_RAPPORT, RAPPORT_TEST);              /* applique au prochain top_mli */
#endif

    /* 3. Interruption top_10us */
    int r = init_interruption();
    if (r != 0) {
        printf("ECHEC initialisation du GIC (%d)\r\n", r);
        return 1;
    }
    printf("Interruption 121 active (front montant). Boucle temps reel...\r\n");

    /* 4. Boucle temps reel */
    uint32_t vus = g_nb_tops;
#ifdef MODE_EQUIPE
    int mecanique_demarree = 0;
    for (;;)
#else
    for (uint32_t k = 0; k < NB_PAS_TEST; k++)
#endif
    {
        /* Attente active du top suivant (pas de WFI : aucun top ne doit etre rate) */
        while (g_nb_tops == vus) { }
        uint32_t n = g_nb_tops;
        XTime t_top = g_t_top;
        if (n - vus > 1U) tops_manques += n - vus - 1U;
        vus = n;

        XTime debut;
        XTime_GetTime(&debut);

        /* Entrees : i_a fige par le FPGA, numero du pas */
        uint32_t ia_b = LIRE(R_IA_BAS);
        uint32_t ia_h = LIRE(R_IA_HAUT);
        uint32_t np   = LIRE(R_NUM_PAS);
        ia = q16_32_vers_double(ia_b, ia_h);
        if (nb_pas > 0U && np != np_prec + 1U) sauts_num_pas++;
        np_prec = np;

        /* Nouvelle consigne de couple resistif (R5 coeur 1) */
        uint32_t c = PARTAGEE->compteur_consignes;
        if (c != cpt_consignes) {
            double tl = (double)PARTAGEE->couple_resistif_N_m;
            if (tl >= 0.0 && tl <= TL_MAX_N_M) TL = tl;
            cpt_consignes = c;
        }

        /* Modele mecanique */
#ifdef MODE_EQUIPE
        if (!mecanique_demarree && LIRE(R_RAPPORT) != 0U) {
            Mechanical_Init(ia, TL);          /* repos, avec les entrees du moment */
            mecanique_demarree = 1;
        }
        if (mecanique_demarree) {
            Mechanical_Step(ia, TL, &s);
        }
#else
        Mechanical_Step(ia, TL, &s);
#endif

        /* f.c.e.m. vers le FPGA : BAS puis HAUT (HAUT valide la valeur) */
        double_vers_q16_32(s.e, &e_bas, &e_haut);
        ECRIRE(R_E_BAS, e_bas);
        ECRIRE(R_E_HAUT, e_haut);

        /* Sorties vers les R5 : num_pas en dernier */
        PARTAGEE->i_a_A         = (float)ia;
        PARTAGEE->omega_m_rad_s = (float)s.wm;
        PARTAGEE->omega_L_rad_s = (float)s.wl;
        DMB();
        PARTAGEE->num_pas = np;

        XTime fin;
        XTime_GetTime(&fin);

        /* Mesures de temps */
        XTime duree = fin - debut, retard = debut - t_top;
        duree_tot += duree;
        retard_tot += retard;
        if (duree > duree_max) duree_max = duree;
        if (retard > retard_max) retard_max = retard;
        if (g_nb_tops != vus) depassements++;         /* le pas suivant a deja commence */

#ifndef MODE_EQUIPE
        if (i_inst < NB_INSTANTS && k == k_instant[i_inst]) {
            ia_inst[i_inst] = ia;   wm_inst[i_inst] = s.wm;   wl_inst[i_inst] = s.wl;
            th_inst[i_inst] = s.theta_s;   e_inst[i_inst] = s.e;   np_inst[i_inst] = np;
            i_inst++;
        }
#endif
        nb_pas++;
    }

    /* 5. Bilan (mode TEST seulement) */
    XScuGic_Disable(&gic, IRQ_TOP_10US);
    ECRIRE(R_RAPPORT, 0U);
    ECRIRE(R_E_BAS, 0U);
    ECRIRE(R_E_HAUT, 0U);

    printf("\r\n--- VALEURS (RAPPORT = %u, TL = %.3f N.m) ---\r\n", (unsigned)RAPPORT_TEST, TL);
    printf("    t [s]     NUM_PAS      i_a [A]   wm [rad/s]   wl [rad/s]  theta_s [rad]     e [V]\r\n");
    for (int i = 0; i < i_inst; i++) {
        printf("%9.3f  %10lu  %11.4f  %11.4f  %11.4f  %13.5f  %9.4f\r\n",
               (k_instant[i] + 1U) * 1e-5, (unsigned long)np_inst[i],
               ia_inst[i], wm_inst[i], wl_inst[i], th_inst[i], e_inst[i]);
    }

    printf("\r\n--- TEMPS (%lu pas de 10 us) ---\r\n", (unsigned long)nb_pas);
    printf("Calcul d'un pas (lecture IA + modele + ecriture E + memoire) : moyen %.3f us, max %.3f us\r\n",
           ticks_vers_us(duree_tot) / nb_pas, ticks_vers_us(duree_max));
    printf("Retard interruption -> debut du calcul : moyen %.3f us, max %.3f us\r\n",
           ticks_vers_us(retard_tot) / nb_pas, ticks_vers_us(retard_max));
    printf("Tops manques : %lu ; sauts de NUM_PAS : %lu ; depassements du pas : %lu\r\n",
           (unsigned long)tops_manques, (unsigned long)sauts_num_pas, (unsigned long)depassements);
    if (tops_manques == 0U && sauts_num_pas == 0U && depassements == 0U)
        printf("AUCUNE ECHEANCE MANQUEE\r\n");
    else
        printf("ECHEANCES MANQUEES DETECTEES\r\n");
    printf("\r\nFin de l'essai d'integration.\r\n");
    return 0;
}
