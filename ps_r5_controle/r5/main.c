/*
 * main.c — Application du Cortex-R5 cœur 0 (bare-metal) : boucle de commande en cascade.
 *
 * Deux essais, choisis par ESSAI_REJEU (matériel de l'exemple du prof, avant intégration) :
 *   ESSAI_REJEU = 1 : test unitaire. Les mesures viennent du journal enregistré dans Simulink
 *                     (journal_simulink.c, généré par generer_journal_c.py) ; le R5 renvoie le d qu'il
 *                     calcule à côté du d de Simulink.
 *   ESSAI_REJEU = 0 : essai de temps seul, avec des mesures fixes (régime établi à 100 rad/s).
 * Dans les deux cas :
 *   - Le timer TTC0 (canal 0) génère une interruption toutes les TS_COURANT = 50 µs (20 kHz).
 *   - La routine d'interruption lit les mesures, appelle controle_pas() et écrit le rapport cyclique.
 *   - Le compteur de cycles du processeur (500 MHz, 2 ns par cycle) mesure à chaque pas :
 *       * la durée de controle_pas() ;
 *       * la période réelle entre deux interruptions (gigue).
 *   - Après N_PAS_ESSAI pas, le timer est arrêté et les résultats sont envoyés par l'UART
 *     (jamais pendant la boucle : un caractère à 115 200 bauds prend environ 87 µs).
 *
 * À l'intégration : la source d'interruption devient top_10us du FPGA (pl_ps_irq0) et
 * lire_mesures() / ecrire_rapport() lisent et écrivent les registres FPGA et la mémoire partagée.
 */
#include "xparameters.h"
#include "xil_printf.h"
#include "xil_cache.h"
#include "xil_exception.h"
#include "xscugic.h"
#include "xttcps.h"
#include "xpseudo_asm.h"
#include "xreg_cortexr5.h"
#include "controle.h"
#include "controle_params.h"

#define GIC_DEVICE_ID   XPAR_SCUGIC_0_DEVICE_ID
#define TTC_DEVICE_ID   XPAR_PSU_TTC_0_DEVICE_ID   /* TTC0, canal 0 (le TTC3 sert à sleep() du BSP) */
#define TTC_INTR_ID     XPAR_XTTCPS_0_INTR
#define FREQ_BOUCLE_HZ  20000U                     /* 1 / TS_COURANT */
#define ESSAI_REJEU     1                          /* 1 : rejeu du journal Simulink ; 0 : mesures fixes */

#if ESSAI_REJEU
#include "journal_simulink.h"
#define N_PAS_ESSAI     N_JOURNAL                  /* toute la simulation : environ 50 000 pas = 2,5 s */
#else
#define N_PAS_ESSAI     20000U                     /* 20 000 pas = 1 s d'essai */
#endif
#define NS_PAR_CYCLE    2U                         /* processeur à 500 MHz */

static XScuGic    gic;
static XTtcPs     ttc;
static controle_t ctrl;

/* Journal de l'essai (en DDR, rempli par l'interruption, lu après l'arrêt du timer) */
static volatile u32 n_pas = 0;
static u32   duree_calcul[N_PAS_ESSAI];   /* cycles passés dans controle_pas()       */
static u32   periode[N_PAS_ESSAI];        /* cycles entre deux entrées d'interruption */
static float d_journal[N_PAS_ESSAI];      /* rapport cyclique calculé                */
static u32   t_entree_prec;

/* ---------- Compteur de cycles du processeur (unité de surveillance des performances) ---------- */
static void compteur_cycles_init(void)
{
    u32 pmcr = mfcp(XREG_CP15_PERF_MONITOR_CTRL);
    pmcr &= ~0x8U;               /* bit 3 (D) à 0 : compter chaque cycle (à 1, le compteur avance tous les 64 cycles) */
    pmcr |= 0x1U | 0x4U;         /* bit 0 (E) : activer ; bit 2 (C) : remettre le compteur de cycles à 0 */
    mtcp(XREG_CP15_PERF_MONITOR_CTRL, pmcr);
    mtcp(XREG_CP15_COUNT_ENABLE_SET, 0x80000000U);           /* bit 31 : démarrer le compteur de cycles */
}

static inline u32 cycles(void)
{
    return mfcp(XREG_CP15_PERF_CYCLE_COUNTER);
}

/* ---------- Entrées / sorties : PROVISOIRES, remplacées à l'intégration ---------- */
static void lire_mesures(mesures_t *m, u32 k)
{
#if ESSAI_REJEU
    /* mesures reçues par Controleur_R5 au pas k de la simulation Simulink */
    m->omega_L_ref = journal_entrees[k][0];
    m->omega_L     = journal_entrees[k][1];
    m->omega_m     = journal_entrees[k][2];
    m->i_a         = journal_entrees[k][3];
    m->i_L_neg     = journal_entrees[k][4];
#else
    /* mesures fixes : régime établi à 100 rad/s (la durée de calcul ne dépend pas des valeurs) */
    (void)k;
    m->omega_L_ref = 100.0f;
    m->omega_L     = 100.0f;
    m->omega_m     = 100.0f;
    m->i_a         = I_ARRET;
    m->i_L_neg     = -I_ARRET;
#endif
}

static void ecrire_rapport(uint8_t rapport)
{
    (void)rapport;   /* intégration : écriture du registre RAPPORT du FPGA */
}

/* ---------- Routine d'interruption : un pas de la boucle de courant ---------- */
static void isr_boucle(void *ref)
{
    (void)ref;
    u32 t_entree = cycles();

    /* acquitter l'interruption du timer */
    XTtcPs_ClearInterruptStatus(&ttc, XTtcPs_GetInterruptStatus(&ttc));

    if (n_pas >= N_PAS_ESSAI) {
        return;
    }

    mesures_t m;
    lire_mesures(&m, n_pas);

    u32 t_debut = cycles();
    float d = controle_pas(&ctrl, &m);
    u32 t_fin = cycles();

    ecrire_rapport(controle_rapport_registre(d));

    duree_calcul[n_pas] = t_fin - t_debut;
    periode[n_pas]      = (n_pas == 0U) ? 0U : (t_entree - t_entree_prec);
    d_journal[n_pas]    = d;
    t_entree_prec = t_entree;
    n_pas++;
}

/* ---------- Initialisation du timer et des interruptions ---------- */
static int timer_init(void)
{
    XTtcPs_Config *cfg = XTtcPs_LookupConfig(TTC_DEVICE_ID);
    if (cfg == NULL) return XST_FAILURE;

    s32 st = XTtcPs_CfgInitialize(&ttc, cfg, cfg->BaseAddress);
    if (st == XST_DEVICE_IS_STARTED) {          /* timer laissé actif par une exécution précédente */
        XTtcPs_Stop(&ttc);
        st = XTtcPs_CfgInitialize(&ttc, cfg, cfg->BaseAddress);
    }
    if (st != XST_SUCCESS) return XST_FAILURE;

    /* mode intervalle : le compteur repart à 0 à chaque période et lève une interruption */
    XTtcPs_SetOptions(&ttc, XTTCPS_OPTION_INTERVAL_MODE | XTTCPS_OPTION_WAVE_DISABLE);

    XInterval intervalle;
    u8 prediviseur;
    XTtcPs_CalcIntervalFromFreq(&ttc, FREQ_BOUCLE_HZ, &intervalle, &prediviseur);
    XTtcPs_SetInterval(&ttc, intervalle);
    XTtcPs_SetPrescaler(&ttc, prediviseur);
    return XST_SUCCESS;
}

static int interruptions_init(void)
{
    XScuGic_Config *cfg = XScuGic_LookupConfig(GIC_DEVICE_ID);
    if (cfg == NULL) return XST_FAILURE;
    if (XScuGic_CfgInitialize(&gic, cfg, cfg->CpuBaseAddress) != XST_SUCCESS) return XST_FAILURE;

    Xil_ExceptionInit();
    Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_INT,
                                 (Xil_ExceptionHandler)XScuGic_InterruptHandler, &gic);

    if (XScuGic_Connect(&gic, TTC_INTR_ID, (Xil_InterruptHandler)isr_boucle, NULL) != XST_SUCCESS)
        return XST_FAILURE;
    XScuGic_Enable(&gic, TTC_INTR_ID);
    XTtcPs_EnableInterrupts(&ttc, XTTCPS_IXR_INTERVAL_MASK);
    Xil_ExceptionEnable();
    return XST_SUCCESS;
}

/* ---------- Rapport de l'essai par l'UART ---------- */
static void envoyer_resultats(void)
{
    u32 dmin = 0xFFFFFFFFU, dmax = 0U, pmin = 0xFFFFFFFFU, pmax = 0U;
    u64 dsomme = 0U;
    for (u32 k = 0; k < N_PAS_ESSAI; k++) {
        if (duree_calcul[k] < dmin) dmin = duree_calcul[k];
        if (duree_calcul[k] > dmax) dmax = duree_calcul[k];
        dsomme += duree_calcul[k];
        if (k > 0U) {
            if (periode[k] < pmin) pmin = periode[k];
            if (periode[k] > pmax) pmax = periode[k];
        }
    }
    xil_printf("\r\n=== Essai de temps reel : %d pas a %d Hz ===\r\n", N_PAS_ESSAI, FREQ_BOUCLE_HZ);
    xil_printf("controle_pas() : min %d ns, moyenne %d ns, max %d ns\r\n",
               dmin * NS_PAR_CYCLE, (u32)(dsomme / N_PAS_ESSAI) * NS_PAR_CYCLE, dmax * NS_PAR_CYCLE);
    xil_printf("periode entre interruptions : min %d ns, max %d ns (attendu 50000 ns)\r\n",
               pmin * NS_PAR_CYCLE, pmax * NS_PAR_CYCLE);

    /* données brutes pour l'analyse sur PC (xil_printf n'affiche pas les float : d en millionièmes) */
#if ESSAI_REJEU
    xil_printf("Essai : rejeu du journal Simulink (test unitaire du controleur)\r\n");
    xil_printf("Colonnes : k = numero du pas ; duree_cycles = duree de controle_pas() en cycles de 2 ns ;\r\n"
               "           periode_cycles = temps depuis l'interruption precedente ;\r\n"
               "           d_r5 = d calcule par le R5 x 10^6 ; d_simulink = d calcule par Simulink x 10^6\r\n");
    xil_printf("DEBUT_DONNEES\r\n");
    xil_printf("k,duree_cycles,periode_cycles,d_r5,d_simulink\r\n");
    for (u32 k = 0; k < N_PAS_ESSAI; k++) {
        xil_printf("%d,%d,%d,%d,%d\r\n", k, duree_calcul[k], periode[k],
                   (s32)(d_journal[k] * 1.0e6f), (s32)(journal_d_simulink[k] * 1.0e6f));
    }
#else
    xil_printf("rapport cyclique calcule au dernier pas : %d millioniemes "
               "(attendu en regime a 100 rad/s : (R*ia + ke*w)/Vdc = 0,3015)\r\n",
               (s32)(d_journal[N_PAS_ESSAI - 1U] * 1.0e6f));
    xil_printf("Colonnes : k = numero du pas ; duree_cycles = duree de controle_pas() en cycles de 2 ns ;\r\n"
               "           periode_cycles = temps depuis l'interruption precedente ; d_millioniemes = d x 10^6\r\n");
    xil_printf("DEBUT_DONNEES\r\n");
    xil_printf("k,duree_cycles,periode_cycles,d_millioniemes\r\n");
    for (u32 k = 0; k < N_PAS_ESSAI; k++) {
        xil_printf("%d,%d,%d,%d\r\n", k, duree_calcul[k], periode[k], (s32)(d_journal[k] * 1.0e6f));
    }
#endif
    xil_printf("FIN_DONNEES\r\n");
}

int main(void)
{
    Xil_ICacheEnable();
    Xil_DCacheEnable();

    xil_printf("\r\nR5 coeur 0 : commande en cascade (TTC0 a 20 kHz)\r\n");

    controle_init(&ctrl);
    compteur_cycles_init();

    if (timer_init() != XST_SUCCESS || interruptions_init() != XST_SUCCESS) {
        xil_printf("Erreur d'initialisation du timer ou des interruptions\r\n");
        return -1;
    }

    XTtcPs_Start(&ttc);
    while (n_pas < N_PAS_ESSAI) {
        /* le processeur attend : tout le travail est fait dans isr_boucle() */
    }
    XTtcPs_Stop(&ttc);

    envoyer_resultats();
    return 0;
}
