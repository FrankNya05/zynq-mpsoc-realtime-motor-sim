/*
 * main_integration.c — Application du R5 cœur 0 dans le système intégré (FPGA + A53 + R5).
 *
 * Fonctionnement :
 *   - Le FPGA envoie top_mli sur l'interruption PL -> PS n° 122 (pl_ps_irq0[1]), toutes les 50 µs
 *     (docs/interfaces.md). Un calcul de la boucle de courant à chaque interruption.
 *     À ce top, IA et IL sont figés sur l'état de fin de période ; le RAPPORT écrit ensuite est appliqué
 *     au top_mli suivant, 50 µs plus tard : exactement le retard d'un pas (Unit Delay) du modèle Simulink.
 *   - NUM_PAS (compteur de top_10us) doit avancer de 5 entre deux calculs : sinon, un pas a été manqué.
 *   - Mesures : i_a et -i_Lb dans les registres du FPGA ; omega_m et omega_L en mémoire partagée (A53).
 *   - Consigne : CONSIGNE_MEMOIRE = 0 -> scénario programmé (0 -> 100 rad/s à 0,05 s, comme Simulink) ;
 *                CONSIGNE_MEMOIRE = 1 -> consigne écrite par le R5 cœur 1 (prise en compte seulement
 *                après une première mise à jour de compteur_consignes).
 *   - Affichage sur l'UART0 (AFFICHAGE_UART) :
 *       0 : aucun affichage. Obligatoire en liaison série : l'UART0 porte alors les trames du R5 cœur 1.
 *       1 : bilan toutes les 10 s (pas manqués, durée du calcul, période), pour montrer en direct que la
 *           commande tient son pas de 50 µs. Possible en liaison Ethernet, l'UART0 étant libre.
 *       2 : journal des N_JOURNAL premiers pas (2,5 s), envoyé une fois rempli (essais 1 à 4).
 *     L'affichage se fait hors interruption : la commande continue pendant l'envoi.
 */
#include "xparameters.h"
#include "xil_printf.h"
#include "xil_cache.h"
#include "xil_exception.h"
#include "xscugic.h"
#include "xpseudo_asm.h"
#include "xreg_cortexr5.h"
#include "controle.h"
#include "controle_params.h"
#include "es_systeme.h"

/* ---------- Réglages ---------- */
#define CONSIGNE_MEMOIRE  1          /* 0 : scénario programmé ; 1 : consigne du R5 cœur 1      */
#define AFFICHAGE_UART    1          /* 0 : rien (obligatoire en liaison série) ; 1 : bilan toutes
                                        les 10 s (liaison Ethernet) ; 2 : journal des 2,5 premières s */
#define AVEC_A53          1          /* 0 : essai R5 + FPGA sans l'A53 (vitesses forcées à 0,
                                        la mémoire partagée n'étant alors pas initialisée)       */
#define N_JOURNAL         50000U     /* pas de commande enregistrés : 50 000 x 50 µs = 2,5 s        */
#define T_ECHELON_S       0.05f      /* scénario : instant de l'échelon de consigne                 */
#define OMEGA_ECHELON     100.0f     /* scénario : consigne après l'échelon [rad/s]                 */
#define OMEGA_MAX         200.0f     /* consigne du PC bornée entre 0 et cette valeur [rad/s]       */

#define PAS_BILAN         200000U    /* bilan tous les 200 000 pas de 50 µs = 10 s                  */

#if AFFICHAGE_UART
#define AFFICHER(...)  xil_printf(__VA_ARGS__)
#else
#define AFFICHER(...)  do { } while (0)
#endif

#define GIC_DEVICE_ID     XPAR_SCUGIC_0_DEVICE_ID
#define IRQ_TOP_MLI       XPS_FPGA1_INT_ID      /* 122 : pl_ps_irq0[1], top_mli (50 µs) */
#define NS_PAR_CYCLE      2U                    /* R5 à 500 MHz        */

static XScuGic    gic;
static controle_t ctrl;

/* Journal (en DDR) */
typedef struct {
    float omega_ref, omega_L, omega_m, i_a, i_L_neg, d;
    u32   duree_cycles;      /* durée de controle_pas()                    */
    u32   periode_cycles;    /* temps depuis le pas de commande précédent   */
} echantillon_t;
static echantillon_t journal[N_JOURNAL];

static volatile u32 n_pas_commande = 0;   /* pas de commande effectués (un toutes les 50 µs) */
static volatile u32 n_irq = 0;            /* interruptions top_mli reçues                    */
static volatile u32 n_pas_manques = 0;    /* NUM_PAS a avancé de plus de 5 entre deux calculs */
static u32 num_pas_prec, t_prec, compteur_consignes_init;

/* Statistiques du bilan périodique : la fenêtre est remplie par l'interruption ; à la demande du
 * programme principal (demande_bilan = 1), l'interruption la copie dans « bilan » puis la remet à zéro.
 * Seule l'interruption écrit dans ces structures : pas d'accès concurrent. */
typedef struct {
    u32 n_pas;          /* pas de commande dans la fenêtre                        */
    u32 n_manques;      /* pas manqués dans la fenêtre                            */
    u32 duree_somme;    /* somme des durées de controle_pas() [cycles]            */
    u32 duree_max;      /* durée max de controle_pas() [cycles]                   */
    u32 isr_max;        /* durée max de l'interruption complète [cycles]          */
    u32 periode_min, periode_max;   /* temps entre deux interruptions [cycles]    */
} fenetre_t;
static fenetre_t fenetre = { 0U, 0U, 0U, 0U, 0U, 0xFFFFFFFFU, 0U };
static fenetre_t bilan;
static volatile u32 demande_bilan = 0;

/* ---------- Compteur de cycles ---------- */
static void compteur_cycles_init(void)
{
    u32 pmcr = mfcp(XREG_CP15_PERF_MONITOR_CTRL);
    pmcr &= ~0x8U;               /* bit 3 (D) à 0 : compter chaque cycle */
    pmcr |= 0x1U | 0x4U;         /* bit 0 (E) : activer ; bit 2 (C) : remise à zéro */
    mtcp(XREG_CP15_PERF_MONITOR_CTRL, pmcr);
    mtcp(XREG_CP15_COUNT_ENABLE_SET, 0x80000000U);
}
static inline u32 cycles(void) { return mfcp(XREG_CP15_PERF_CYCLE_COUNTER); }

/* ---------- Consigne ---------- */
static float consigne(u32 k)
{
#if CONSIGNE_MEMOIRE
    (void)k;
    if (es_lire_compteur_consignes() == compteur_consignes_init) {
        return 0.0f;                         /* aucune consigne reçue du PC : moteur à l'arrêt */
    }
    float w = es_lire_consigne();
    if (!(w >= 0.0f)) w = 0.0f;              /* aussi vrai pour une valeur non numérique (NaN) */
    if (w > OMEGA_MAX) w = OMEGA_MAX;
    return w;
#else
    return ((float)k * TS_COURANT >= T_ECHELON_S) ? OMEGA_ECHELON : 0.0f;
#endif
}

/* ---------- Interruption top_mli : un pas de la boucle de courant ---------- */
static void isr_top_mli(void *ref)
{
    (void)ref;
    u32 t_entree = cycles();
    n_irq++;

    u32 num_pas = es_lire_num_pas();

    u32 k = n_pas_commande;
    mesures_t m;
    m.omega_L_ref = consigne(k);
#if AVEC_A53
    es_lire_vitesses(&m.omega_m, &m.omega_L);
#else
    m.omega_m = 0.0f;                        /* rotor bloqué : e = 0 dans le FPGA */
    m.omega_L = 0.0f;
#endif
    m.i_a     = es_lire_ia();
    m.i_L_neg = es_lire_il_neg();

    u32 t_debut = cycles();
    float d = controle_pas(&ctrl, &m);
    u32 t_fin = cycles();

    es_ecrire_rapport(controle_rapport_registre(d));

    if (k > 0U && (num_pas - num_pas_prec) != 5U) {
        n_pas_manques++;
        fenetre.n_manques++;
    }
    if (k < N_JOURNAL) {
        echantillon_t *e = &journal[k];
        e->omega_ref = m.omega_L_ref;  e->omega_L = m.omega_L;  e->omega_m = m.omega_m;
        e->i_a = m.i_a;  e->i_L_neg = m.i_L_neg;  e->d = d;
        e->duree_cycles   = t_fin - t_debut;
        e->periode_cycles = (k == 0U) ? 0U : (t_entree - t_prec);
    }
    /* Statistiques du bilan */
    u32 duree = t_fin - t_debut;
    fenetre.n_pas++;
    fenetre.duree_somme += duree;
    if (duree > fenetre.duree_max) fenetre.duree_max = duree;
    if (k > 0U) {
        u32 periode = t_entree - t_prec;
        if (periode < fenetre.periode_min) fenetre.periode_min = periode;
        if (periode > fenetre.periode_max) fenetre.periode_max = periode;
    }

    num_pas_prec = num_pas;
    t_prec = t_entree;
    n_pas_commande = k + 1U;

    u32 duree_isr = cycles() - t_entree;
    if (duree_isr > fenetre.isr_max) fenetre.isr_max = duree_isr;
    if (demande_bilan) {
        bilan = fenetre;
        fenetre = (fenetre_t){ 0U, 0U, 0U, 0U, 0U, 0xFFFFFFFFU, 0U };
        demande_bilan = 0U;
    }
}

/* ---------- Initialisation des interruptions ---------- */
static int interruptions_init(void)
{
    XScuGic_Config *cfg = XScuGic_LookupConfig(GIC_DEVICE_ID);
    if (cfg == NULL) return XST_FAILURE;
    if (XScuGic_CfgInitialize(&gic, cfg, cfg->CpuBaseAddress) != XST_SUCCESS) return XST_FAILURE;

    Xil_ExceptionInit();
    Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_INT,
                                 (Xil_ExceptionHandler)XScuGic_InterruptHandler, &gic);

    /* top_mli est une impulsion de 10 ns : interruption sur front montant (0x3), avant l'activation */
    XScuGic_SetPriorityTriggerType(&gic, IRQ_TOP_MLI, 0xA0, 0x3);
    if (XScuGic_Connect(&gic, IRQ_TOP_MLI, (Xil_InterruptHandler)isr_top_mli, NULL) != XST_SUCCESS)
        return XST_FAILURE;
    XScuGic_Enable(&gic, IRQ_TOP_MLI);
    Xil_ExceptionEnable();
    return XST_SUCCESS;
}

/* ---------- Bilan périodique ---------- */
#if AFFICHAGE_UART == 1
static void afficher_bilan(void)
{
    demande_bilan = 1U;              /* l'interruption suivante copie la fenêtre (50 µs au plus) */
    while (demande_bilan) {
    }
    u32 moy = (bilan.n_pas > 0U) ? bilan.duree_somme / bilan.n_pas : 0U;
    xil_printf("\r\n[R5 coeur 0] t = %d s : %d pas de commande, %d manques (total depuis le depart : %d)\r\n",
               n_pas_commande / 20000U, bilan.n_pas, bilan.n_manques, n_pas_manques);
    xil_printf("  controle_pas() : moyenne %d ns, max %d ns ; interruption complete : max %d ns\r\n",
               moy * NS_PAR_CYCLE, bilan.duree_max * NS_PAR_CYCLE, bilan.isr_max * NS_PAR_CYCLE);
    xil_printf("  periode de commande : min %d ns, max %d ns (attendu 50000 ns)\r\n",
               bilan.periode_min * NS_PAR_CYCLE, bilan.periode_max * NS_PAR_CYCLE);
}
#endif

/* ---------- Envoi du journal ---------- */
#if AFFICHAGE_UART == 2
static void envoyer_journal(void)
{
    u32 dmax = 0U, pmin = 0xFFFFFFFFU, pmax = 0U;
    u64 dsomme = 0U;
    for (u32 k = 0; k < N_JOURNAL; k++) {
        if (journal[k].duree_cycles > dmax) dmax = journal[k].duree_cycles;
        dsomme += journal[k].duree_cycles;
        if (k > 0U) {
            if (journal[k].periode_cycles < pmin) pmin = journal[k].periode_cycles;
            if (journal[k].periode_cycles > pmax) pmax = journal[k].periode_cycles;
        }
    }
    xil_printf("\r\n=== Systeme integre : %d pas de commande (50 us) ===\r\n", N_JOURNAL);
    xil_printf("interruptions top_mli recues : %d ; pas manques : %d\r\n", n_irq, n_pas_manques);
    xil_printf("controle_pas() : moyenne %d ns, max %d ns\r\n",
               (u32)(dsomme / N_JOURNAL) * NS_PAR_CYCLE, dmax * NS_PAR_CYCLE);
    xil_printf("periode de commande : min %d ns, max %d ns (attendu 50000 ns)\r\n",
               pmin * NS_PAR_CYCLE, pmax * NS_PAR_CYCLE);
    xil_printf("Colonnes : k ; consigne, omega_L, omega_m en mrad/s ; i_a, i_L_neg en mA ; d x 10^6 ;\r\n"
               "           duree et periode en cycles de 2 ns\r\n");
    xil_printf("DEBUT_DONNEES\r\n");
    xil_printf("k,consigne,omega_L,omega_m,i_a,i_L_neg,d,duree_cycles,periode_cycles\r\n");
    for (u32 k = 0; k < N_JOURNAL; k++) {
        const echantillon_t *e = &journal[k];
        xil_printf("%d,%d,%d,%d,%d,%d,%d,%d,%d\r\n", k,
                   (s32)(e->omega_ref * 1000.0f), (s32)(e->omega_L * 1000.0f), (s32)(e->omega_m * 1000.0f),
                   (s32)(e->i_a * 1000.0f), (s32)(e->i_L_neg * 1000.0f), (s32)(e->d * 1.0e6f),
                   e->duree_cycles, e->periode_cycles);
    }
    xil_printf("FIN_DONNEES\r\n");
}
#endif

int main(void)
{
    Xil_ICacheEnable();
    Xil_DCacheEnable();
    AFFICHER("\r\nR5 coeur 0 : commande en cascade, systeme integre (top_mli, IRQ %d)\r\n", IRQ_TOP_MLI);

    if (es_init() != XST_SUCCESS) {
        AFFICHER("Erreur : region MPU de la memoire partagee\r\n");
        return -1;
    }
    controle_init(&ctrl);
    compteur_cycles_init();
    compteur_consignes_init = es_lire_compteur_consignes();
    es_ecrire_rapport(controle_rapport_registre(V_ARRET / VDC));   /* rapport de départ */

#if AVEC_A53
    /* Attendre que l'A53 publie ses premières vitesses : avant, la mémoire partagée n'est pas initialisée */
    AFFICHER("Attente de l'A53 (num_pas en memoire partagee)...\r\n");
    while (es_lire_num_pas_a53() == 0U) {
    }
    AFFICHER("A53 actif : demarrage de la commande\r\n");
#endif

    if (interruptions_init() != XST_SUCCESS) {
        AFFICHER("Erreur d'initialisation des interruptions\r\n");
        return -1;
    }

#if AFFICHAGE_UART == 2
    /* Attente du remplissage du journal (2,5 s si top_mli arrive bien) */
    while (n_pas_commande < N_JOURNAL) {
    }
    envoyer_journal();
#endif

#if AFFICHAGE_UART == 1
    u32 prochain_bilan = PAS_BILAN;
#endif
    while (1) {
        /* la commande continue sous interruption */
#if AFFICHAGE_UART == 1
        if (n_pas_commande >= prochain_bilan) {
            prochain_bilan += PAS_BILAN;
            afficher_bilan();
        }
#endif
    }
}
