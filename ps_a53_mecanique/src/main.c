/*
 * ps_a53_mecanique - Modele mecanique a deux masses en temps reel
 * Cortex-A53, bare-metal (standalone), Vitis 2022.2
 *
 * Une iteration de la boucle = un pas de 10 us, cadence par top_10us du FPGA :
 *   1. attendre top_10us (interruption pl_ps_irq0 -> GIC, ou scrutation de NUM_PAS)
 *   2. lire i_a (IA_BAS, IA_HAUT, Q16.32) et le couple resistif (memoire partagee)
 *   3. x(k+1) = Ad x(k) + Bd [kt*i_a ; T_L]                       (mech_model.c)
 *   4. ecrire e = ke*omega_m dans le FPGA (E_BAS puis E_HAUT)    <- chemin critique
 *   5. publier i_a, omega_m, omega_L puis num_pas (en dernier) en memoire partagee
 *
 * Interfaces : docs/interfaces.md, reprises dans interfaces_a53.h.
 * Structure "superloop avec interruption" (chap. 4) : ISR minimale, calcul dans
 * la boucle, aucun affichage console dans la boucle temps reel.
 *
 * Options de compilation (symboles du compilateur dans Vitis) :
 *   BENCH_ONLY   mesure isolee de mech_step puis arret (carte sans bitstream)
 *   SYNC_PAR_IRQ 1 = interruption top_10us (defaut), 0 = scrutation de NUM_PAS
 *   DOUBLURE_FPGA sans FPGA : l'A53 cadence lui-meme les pas de 10 us (compteur
 *                generique) et calcule le buck (doublure_fpga.c, coefficients du
 *                module fpga). Lit `rapport` en memoire partagee (R5 coeur 0) et
 *                publie i_a, omega_m, omega_L, num_pas comme en mode normal.
 *                Permet de tester R5 + reseau + PC sur la carte sans le .xsa.
 */
#include <stdint.h>
#include "xparameters.h"
#include "xil_types.h"
#include "xstatus.h"
#include "xil_io.h"
#include "xil_mmu.h"
#include "xil_cache.h"
#include "xil_exception.h"
#include "xil_printf.h"
#include "xscugic.h"

#include "mech_model.h"
#include "interfaces_a53.h"
#ifdef DOUBLURE_FPGA
#include "doublure_fpga.h"
#endif

#ifdef DOUBLURE_FPGA          /* pas de FPGA : pas d'interruption top_10us */
#undef SYNC_PAR_IRQ
#define SYNC_PAR_IRQ 0
#endif
#ifndef SYNC_PAR_IRQ
#define SYNC_PAR_IRQ 1
#endif
/* Couple resistif accepte depuis la memoire partagee (au-dela : valeur ignoree).
 * La memoire n'est pas initialisee a la mise sous tension. */
#ifndef TL_MAX_N_M
#define TL_MAX_N_M 50.0f
#endif
#ifndef BENCH_STEPS
#define BENCH_STEPS 200000U
#endif
#ifndef XPAR_SCUGIC_SINGLE_DEVICE_ID
#define XPAR_SCUGIC_SINGLE_DEVICE_ID XPAR_SCUGIC_0_DEVICE_ID
#endif

/* ------------------------------------------------------------------------- */
/* Compteurs de temps : meme methode que le module timing_a53 du labo 2       */
/*   - CNTPCT_EL0 : compteur generique (horloge fixe ~100 MHz, 10 ns)          */
/*   - PMCCNTR_EL0 : cycles CPU (1,2 GHz), eteint au reset                     */
/* ------------------------------------------------------------------------- */
#define IOU_SCNTRS_CNTCR      0xFF260000UL   /* bit 0 = enable (UG1087)        */
#define IOU_SCNTRS_BASE_FREQ  0xFF260020UL   /* frequence (Hz)                 */

static inline uint64_t cnt_now(void)
{
    uint64_t v;
    __asm__ volatile("isb\n\tmrs %0, cntpct_el0" : "=r"(v) :: "memory");
    return v;
}

static inline uint64_t cyc_now(void)
{
    uint64_t v;
    __asm__ volatile("isb\n\tmrs %0, pmccntr_el0" : "=r"(v) :: "memory");
    return v;
}

static inline uint64_t cnt_freq(void)
{
    uint64_t f;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(f));
    return f;
}

static uint64_t g_cnt_hz;

static inline uint32_t cnt_to_ns(uint64_t d)
{
    return (uint32_t)((d * 1000000000ULL) / g_cnt_hz);
}

static void spin(volatile uint32_t n) { while (n--) { __asm__ volatile("" ::: "memory"); } }

/* Demarre les deux compteurs si necessaire (lancement JTAG sans FSBL). */
static void timers_init(void)
{
    uint64_t el, v;
    __asm__ volatile("mrs %0, CurrentEL" : "=r"(el));
    el = (el >> 2) & 3U;

    g_cnt_hz = cnt_freq();
#ifdef XPAR_CPU_CORTEXA53_0_TIMESTAMP_CLK_FREQ
    if (g_cnt_hz == 0) g_cnt_hz = XPAR_CPU_CORTEXA53_0_TIMESTAMP_CLK_FREQ;
#endif
    if (g_cnt_hz == 0) g_cnt_hz = 100000000ULL;

    uint64_t a = cnt_now(); spin(10000); uint64_t b = cnt_now();
    if (a == b && el == 3) {                       /* compteur systeme arrete */
        Xil_Out32(IOU_SCNTRS_BASE_FREQ, (u32)g_cnt_hz);
        Xil_Out32(IOU_SCNTRS_CNTCR, Xil_In32(IOU_SCNTRS_CNTCR) | 1U);
        a = cnt_now(); spin(10000); b = cnt_now();
    }

    if (el == 3) {                                 /* PMU active en mode securise */
        __asm__ volatile("mrs %0, mdcr_el3" : "=r"(v));
        v |= (1ULL << 17);
        __asm__ volatile("msr mdcr_el3, %0" :: "r"(v));
    }
    __asm__ volatile("msr pmccfiltr_el0, %0" :: "r"(0ULL));
    __asm__ volatile("mrs %0, pmcr_el0" : "=r"(v));
    v |= (1ULL << 0) | (1ULL << 2) | (1ULL << 6);
    v &= ~(1ULL << 3);
    __asm__ volatile("msr pmcr_el0, %0" :: "r"(v));
    __asm__ volatile("msr pmcntenset_el0, %0" :: "r"(1ULL << 31));
    __asm__ volatile("isb" ::: "memory");

    uint64_t c0 = cyc_now(); spin(1000); uint64_t c1 = cyc_now();
    uint64_t n0 = cnt_now(), k0 = cyc_now();
    while (cnt_now() - n0 < g_cnt_hz / 100U) { }      /* fenetre de 10 ms */
    uint64_t k1 = cyc_now(), n1 = cnt_now();
    uint32_t mhz = (uint32_t)(((k1 - k0) * g_cnt_hz / (n1 - n0)) / 1000000ULL);

    xil_printf("EL%d | CNTPCT %s, CNTFRQ = %u Hz | PMCCNTR %s | CPU mesure = %u MHz\r\n",
               (int)el, (a != b) ? "actif" : "ARRETE", (unsigned)g_cnt_hz,
               (c1 != c0) ? "actif" : "INACTIF", (unsigned)mhz);
}

/* ------------------------------------------------------------------------- */
/* Interruption top_10us                                                      */
/* ------------------------------------------------------------------------- */
#if SYNC_PAR_IRQ
static XScuGic g_gic;
static volatile uint32_t g_nb_top = 0;      /* modifie par l'ISR -> volatile */
static volatile uint64_t g_instant_top = 0; /* instant d'entree dans l'ISR   */

static void isr_top_10us(void *ref)
{
    (void)ref;
    g_instant_top = cnt_now();
    g_nb_top++;
}

static int config_irq_top_10us(void)
{
    XScuGic_Config *cfg = XScuGic_LookupConfig(XPAR_SCUGIC_SINGLE_DEVICE_ID);
    if (cfg == NULL) return XST_FAILURE;
    if (XScuGic_CfgInitialize(&g_gic, cfg, cfg->CpuBaseAddress) != XST_SUCCESS)
        return XST_FAILURE;
    Xil_ExceptionInit();
    Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_INT,
                                 (Xil_ExceptionHandler)XScuGic_InterruptHandler, &g_gic);
    /* priorite la plus haute (0x08), front montant (0x3) */
    XScuGic_SetPriorityTriggerType(&g_gic, FPGA_IRQ_TOP_10US, 0x08, 0x3);
    if (XScuGic_Connect(&g_gic, FPGA_IRQ_TOP_10US,
                        (Xil_InterruptHandler)isr_top_10us, NULL) != XST_SUCCESS)
        return XST_FAILURE;
    XScuGic_Enable(&g_gic, FPGA_IRQ_TOP_10US);
    Xil_ExceptionEnable();
    return XST_SUCCESS;
}
#endif

static inline uint32_t lire_top(void)
{
#if SYNC_PAR_IRQ
    return g_nb_top;
#else
    return Xil_In32(FPGA_BASE_ADDR + REG_NUM_PAS);
#endif
}

/* ------------------------------------------------------------------------- */
/* Diagnostic temporel (pour le budget temporel ; lisible au debogueur :      */
/* XSCT "print g_diag" ou "mrd &g_diag"). Pas dans la memoire partagee tant   */
/* que docs/interfaces.md ne le prevoit pas.                                  */
/* ------------------------------------------------------------------------- */
typedef struct {
    uint32_t duree_pas_ns;      /* duree du dernier pas                     */
    uint32_t duree_pas_max_ns;  /* pire cas observe (WCET mesure)           */
    uint32_t latence_max_ns;    /* pire latence ISR -> debut du calcul      */
    uint32_t pas_manques;       /* top_10us arrives avant la fin du calcul  */
    uint32_t nb_pas;            /* pas calcules                             */
} diag_a53_t;

volatile diag_a53_t g_diag;

/* ------------------------------------------------------------------------- */
/* Mesure isolee du temps d'execution d'un pas (pour le budget temporel)      */
/* ------------------------------------------------------------------------- */
static void bench_step(void)
{
#if BENCH_STEPS > 0
    mech_state_t m;
    mech_init(&m);
    uint64_t ovh_c = ~0ULL, ovh_n = ~0ULL;
    for (int i = 0; i < 1000; i++) {            /* cout d'une mesure vide */
        uint64_t n0 = cnt_now(), c0 = cyc_now(), c1 = cyc_now(), n1 = cnt_now();
        if (c1 - c0 < ovh_c) ovh_c = c1 - c0;
        if (n1 - n0 < ovh_n) ovh_n = n1 - n0;
    }

    /* 1) premier appel apres vidage des caches (pire cas "cache froid") */
    Xil_DCacheFlush();
    Xil_ICacheInvalidate();
    uint64_t c0 = cyc_now();
    mech_step(&m, 49.0, MECH_TL_DEFAULT_NM);
    uint64_t cold = cyc_now() - c0;
    cold = (cold > ovh_c) ? cold - ovh_c : 0;

    /* 2) regime permanent, IRQ masquees */
    uint64_t cmin = ~0ULL, cmax = 0, csum = 0, nmax = 0;
    for (uint32_t i = 0; i < BENCH_STEPS; i++) {
        double ia = (i & 1U) ? 50.0 : 49.0;     /* entree qui varie */
        uint64_t n0 = cnt_now();
        uint64_t k0 = cyc_now();
        mech_step(&m, ia, MECH_TL_DEFAULT_NM);
        uint64_t k = cyc_now() - k0;
        uint64_t n = cnt_now() - n0;
        k = (k > ovh_c) ? k - ovh_c : 0;
        n = (n > ovh_n) ? n - ovh_n : 0;
        if (k < cmin) cmin = k;
        if (k > cmax) cmax = k;
        if (n > nmax) nmax = n;
        csum += k;
    }
    xil_printf("\r\n--- Bench mech_step : %u pas, IRQ masquees ---\r\n", (unsigned)BENCH_STEPS);
    xil_printf("Cout d'une mesure vide : %u cycles / %u ticks (retranche)\r\n", (unsigned)ovh_c, (unsigned)ovh_n);
    xil_printf("Cache froid (1er pas)  : %u cycles\r\n", (unsigned)cold);
    xil_printf("Regime permanent       : min %u, moy %u, max %u cycles\r\n",
               (unsigned)cmin, (unsigned)(csum / BENCH_STEPS), (unsigned)cmax);
    xil_printf("Max (compteur generique): %u ns  -> budget 10000 ns\r\n", cnt_to_ns(nmax));
    xil_printf("Controle : wm final = %d mrad/s\r\n", (int)(m.wm * 1000.0));
#ifdef DOUBLURE_FPGA
    {
        doublure_fpga_t d;
        doublure_fpga_init(&d);
        uint64_t dmax = 0, dsum = 0;
        for (uint32_t i = 0; i < 20000U; i++) {
            uint64_t k0 = cyc_now();
            (void)doublure_fpga_pas_10us(&d, 75U, 30.0);
            uint64_t k = cyc_now() - k0;
            if (k > dmax) dmax = k;
            dsum += k;
        }
        xil_printf("Doublure FPGA (50 sous-pas) : moy %u, max %u cycles\r\n",
                   (unsigned)(dsum / 20000U), (unsigned)dmax);
    }
#endif
#endif
}

/* ------------------------------------------------------------------------- */
int main(void)
{
    mech_state_t m;
    float t_l_N_m = (float)MECH_TL_DEFAULT_NM;

    xil_printf("\r\n=== A53 : modele mecanique 2 masses, Ts = 10 us ===\r\n");
    timers_init();

    /* Memoire partagee non cacheable (bloc de 2 Mo qui contient 0x0700_0000). */
    Xil_SetTlbAttributes(MEM_PARTAGEE_ADDR, NORM_NONCACHE);

    bench_step();                       /* avant l'activation des interruptions */
#ifdef BENCH_ONLY
    xil_printf("BENCH_ONLY_FIN\r\n");
    return XST_SUCCESS;                 /* carte sans bitstream : on s'arrete */
#endif

    mech_init(&m);

#ifdef DOUBLURE_FPGA
    doublure_fpga_t fpga;
    doublure_fpga_init(&fpga);
    const uint64_t periode = g_cnt_hz / 100000ULL;     /* 10 us en ticks */
    double e_V = 0.0;
    uint32_t duree_max = 0, manques = 0, nb = 0;
    xil_printf("Mode DOUBLURE_FPGA : l'A53 cadence les pas et calcule le buck.\r\n");
    xil_printf("Boucle temps reel demarree (plus d'affichage).\r\n");
    uint64_t echeance = cnt_now() + periode;           /* apres les affichages */

    for (;;) {
        while ((int64_t)(cnt_now() - echeance) < 0) { }
        uint64_t t0 = cnt_now();
        echeance += periode;
        if ((int64_t)(t0 - echeance) >= 0) {           /* en retard d'un pas ou plus */
            manques++;
            echeance = t0 + periode;
        }

        /* i_a "fige au top" = sortie de la doublure au pas precedent */
        double i_a_A = fpga.x[2];
        if (MEM_PARTAGEE->compteur_consignes != 0U) {
            float c = MEM_PARTAGEE->couple_resistif_N_m;
            if (c >= 0.0f && c <= TL_MAX_N_M) t_l_N_m = c;   /* rejette NaN et valeurs aberrantes */
        }

        mech_step(&m, i_a_A, (double)t_l_N_m);
        e_V = KE_V_S_RAD * m.wm;

        MEM_PARTAGEE->i_a_A         = (float)i_a_A;
        MEM_PARTAGEE->omega_m_rad_s = (float)m.wm;
        MEM_PARTAGEE->omega_L_rad_s = (float)m.wl;
        DMB();
        MEM_PARTAGEE->num_pas = fpga.num_pas;

        /* Le "FPGA" calcule les 10 us suivants avec le rapport du R5 coeur 0 */
        (void)doublure_fpga_pas_10us(&fpga, MEM_PARTAGEE->rapport, e_V);

        uint32_t duree = cnt_to_ns(cnt_now() - t0);
        if (duree > duree_max) duree_max = duree;
        nb++;
        g_diag.duree_pas_ns     = duree;
        g_diag.duree_pas_max_ns = duree_max;
        g_diag.latence_max_ns   = 0;
        g_diag.pas_manques      = manques;
        g_diag.nb_pas           = nb;
    }
#else
    {
        uint32_t bas, haut;
        double_vers_q16_32(0.0, &bas, &haut);
        Xil_Out32(FPGA_BASE_ADDR + REG_E_BAS, bas);
        Xil_Out32(FPGA_BASE_ADDR + REG_E_HAUT, haut);
    }

#if SYNC_PAR_IRQ
    if (config_irq_top_10us() != XST_SUCCESS) {
        xil_printf("ERREUR : configuration de l'interruption top_10us\r\n");
        return XST_FAILURE;
    }
#endif
    xil_printf("Boucle temps reel demarree (plus d'affichage).\r\n");

    uint32_t dernier = lire_top();
    uint32_t duree_max = 0, latence_max = 0, manques = 0, nb = 0;

    for (;;) {
        /* 1. Attente active du prochain top (pas de WFI : un top arrive entre le
         *    test et le WFI ferait dormir le coeur jusqu'au suivant). */
        uint32_t top;
        while ((top = lire_top()) == dernier) { }
        uint64_t t0 = cnt_now();
        if (top - dernier > 1U) manques += top - dernier - 1U;
        dernier = top;

        /* 2. Entrees : i_a fige au top_10us, couple resistif du R5 coeur 1 */
        uint32_t num_pas = Xil_In32(FPGA_BASE_ADDR + REG_NUM_PAS);
        uint32_t ia_bas  = Xil_In32(FPGA_BASE_ADDR + REG_IA_BAS);
        uint32_t ia_haut = Xil_In32(FPGA_BASE_ADDR + REG_IA_HAUT);
        double   i_a_A   = q16_32_vers_double(ia_bas, ia_haut);
        if (MEM_PARTAGEE->compteur_consignes != 0U) {    /* 0 = jamais ecrit */
            float c = MEM_PARTAGEE->couple_resistif_N_m;
            if (c >= 0.0f && c <= TL_MAX_N_M) t_l_N_m = c;   /* rejette NaN et valeurs aberrantes */
        }

        /* 3. Modele mecanique */
        mech_step(&m, i_a_A, (double)t_l_N_m);

        /* 4. f.c.e.m. vers le FPGA : E_BAS puis E_HAUT (qui valide la valeur) */
        uint32_t e_bas, e_haut;
        double_vers_q16_32(KE_V_S_RAD * m.wm, &e_bas, &e_haut);
        Xil_Out32(FPGA_BASE_ADDR + REG_E_BAS, e_bas);
        Xil_Out32(FPGA_BASE_ADDR + REG_E_HAUT, e_haut);

        /* 5. Memoire partagee : donnees puis num_pas en dernier */
        MEM_PARTAGEE->i_a_A         = (float)i_a_A;
        MEM_PARTAGEE->omega_m_rad_s = (float)m.wm;
        MEM_PARTAGEE->omega_L_rad_s = (float)m.wl;
        DMB();
        MEM_PARTAGEE->num_pas = num_pas;

        /* Diagnostic */
        uint32_t duree = cnt_to_ns(cnt_now() - t0);
        if (duree > duree_max) duree_max = duree;
#if SYNC_PAR_IRQ
        uint32_t lat = cnt_to_ns(t0 - g_instant_top);
        if (lat > latence_max) latence_max = lat;
#endif
        if (lire_top() != top) manques++;      /* le pas suivant a deja commence */
        nb++;
        g_diag.duree_pas_ns     = duree;
        g_diag.duree_pas_max_ns = duree_max;
        g_diag.latence_max_ns   = latence_max;
        g_diag.pas_manques      = manques;
        g_diag.nb_pas           = nb;
    }
#endif /* DOUBLURE_FPGA */
    return 0;
}
