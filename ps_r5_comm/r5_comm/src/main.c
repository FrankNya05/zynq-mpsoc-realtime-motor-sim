/**
 * @file  main.c
 * @brief r5_comm : application du R5 cœur 1 (FreeRTOS + lwIP), liaison avec le PC.
 *
 * Rôle (énoncé + docs/interfaces.md) :
 *   1. Tâche d'ACQUISITION, toutes les 1 ms : lit un échantillon cohérent dans la mémoire
 *      partagée (num_pas, i_a, omega_m, omega_L écrits par l'A53) et le dépose dans le
 *      tampon circulaire. 1 ms = 100 pas de 10 us : c'est la décimation par 100.
 *   2. Tâche d'ENVOI : vide le tampon vers le PC (série ou UDP, voir config_r5_comm.h)
 *      et affiche un bilan toutes les 10 s (mesures pour le budget temporel).
 *   3. Tâche de RÉCEPTION : attend les consignes du PC (omega_L*, T_L), vérifie leurs bornes,
 *      les écrit dans la mémoire partagée puis incrémente compteur_consignes.
 *
 *   A53 --(mémoire partagée, 10 us)--> [ACQUISITION 1 ms] --> tampon --> [ENVOI] --> PC
 *   PC  --> [RÉCEPTION] --(mémoire partagée)--> R5 cœur 0 (omega_L*) et A53 (T_L)
 *
 * Aucune interruption du FPGA n'est utilisée sur ce cœur : 100 000 interruptions/s seraient
 * inutiles pour un affichage à 1 000 points/s (décision de docs/interfaces.md).
 */
#include "xparameters.h"
#include "xil_printf.h"
#include "xpseudo_asm.h"
#include "xreg_cortexr5.h"
#include "FreeRTOS.h"
#include "task.h"
#include "config_r5_comm.h"
#include "memoire_partagee.h"
#include "tampon_circulaire.h"
#include "liaison_pc.h"

#if LIAISON_UDP
#include "lwip/sys.h"
/* Le modèle Xilinx impose sys_thread_new pour toute tâche qui utilise lwIP */
#define CREER_TACHE(nom, f, pile, prio) (void)sys_thread_new((nom), (f), NULL, (pile), (prio))
#else
#define CREER_TACHE(nom, f, pile, prio) (void)xTaskCreate((f), (nom), (pile), NULL, (prio), NULL)
#endif

/* ===================================================================== Compteur de cycles */
/* Compteur de cycles du R5 (PMU), comme le R5 cœur 0 : 1 cycle = 2 ns à 500 MHz. */
static void compteur_cycles_init(void)
{
    u32 pmcr = mfcp(XREG_CP15_PERF_MONITOR_CTRL);
    pmcr &= ~0x8U;                          /* D = 0 : compter chaque cycle (pas 1 sur 64) */
    pmcr |= 0x1U | 0x4U;                    /* E = 1 : marche ; C = 1 : remise à zéro      */
    mtcp(XREG_CP15_PERF_MONITOR_CTRL, pmcr);
    mtcp(XREG_CP15_COUNT_ENABLE_SET, 0x80000000U);
}
static inline u32 cycles(void) { return mfcp(XREG_CP15_PERF_CYCLE_COUNTER); }

/* ===================================================================== Mesures */
/* Écrites par une seule tâche chacune, lues par la tâche d'envoi pour le bilan. */
typedef struct {
    u32 activations;        /* réveils de la tâche d'acquisition                         */
    u32 echantillons;       /* échantillons nouveaux déposés dans le tampon              */
    u32 figes;              /* num_pas inchangé depuis la dernière lecture (A53 arrêté ?) */
    u32 incoherents;        /* 3 lectures incohérentes de suite                          */
    u32 relectures;         /* lectures cohérentes au 2e ou 3e essai                     */
    u32 dnum_min, dnum_max; /* écart entre deux num_pas successifs (attendu : 100)       */
    u32 dnum_hors;          /* écarts différents de 100                                  */
    u32 duree_max;          /* durée d'une acquisition [cycles] (WCET observé)           */
    u64 duree_somme;
    u32 periode_min, periode_max;  /* temps entre deux réveils [cycles] (gigue)           */
    echantillon_t dernier;
} mesures_acq_t;

typedef struct {
    u32 envoyes, echecs;
    u32 duree_max;          /* durée d'un appel à liaison_envoyer [cycles], attente de place
                             * dans la FIFO série comprise (la tâche dort pendant cette attente) */
} mesures_envoi_t;

typedef struct {
    u32 acceptees, hors_bornes;
    float omega_L, couple;  /* dernière consigne acceptée */
} mesures_rx_t;

static volatile mesures_acq_t   s_acq   = { .dnum_min = 0xFFFFFFFFU, .periode_min = 0xFFFFFFFFU };
static volatile mesures_envoi_t s_envoi;
static volatile mesures_rx_t    s_rx;
static volatile int             s_liaison_ok;

/* ===================================================================== Tâche d'acquisition */
static void tache_acquisition(void *p)
{
    (void)p;
    TickType_t reveil = xTaskGetTickCount();
    u32 num_prec = 0U, t_prec = 0U;
    int premier = 1;

    for (;;) {
        vTaskDelayUntil(&reveil, pdMS_TO_TICKS(PERIODE_ACQUISITION_MS));
        u32 t0 = cycles();

        if (s_acq.activations > 0U) {
            u32 per = t0 - t_prec;
            if (per < s_acq.periode_min) s_acq.periode_min = per;
            if (per > s_acq.periode_max) s_acq.periode_max = per;
        }
        t_prec = t0;
        s_acq.activations++;

        echantillon_t e;
        int essais = partage_lire_echantillon(&e);
        if (essais == 0) {
            s_acq.incoherents++;
        } else {
            if (essais > 1) s_acq.relectures++;
            if (!premier && e.num_pas == num_prec) {
                s_acq.figes++;                       /* rien de nouveau : ne pas envoyer */
            } else {
                if (!premier) {
                    u32 d = e.num_pas - num_prec;
                    if (d < s_acq.dnum_min) s_acq.dnum_min = d;
                    if (d > s_acq.dnum_max) s_acq.dnum_max = d;
                    if (d != DECIMATION_NOMINALE) s_acq.dnum_hors++;
                }
                premier  = 0;
                num_prec = e.num_pas;
                (void)tampon_deposer(&e);            /* tampon plein : perte comptée dedans */
                s_acq.echantillons++;
                s_acq.dernier = e;
            }
        }

        u32 duree = cycles() - t0;
        if (duree > s_acq.duree_max) s_acq.duree_max = duree;
        s_acq.duree_somme += duree;
    }
}

/* ===================================================================== Bilan */
static void afficher_bilan(u32 secondes)
{
    u32 act  = s_acq.activations;
    u32 moy  = (act > 0U) ? (u32)(s_acq.duree_somme / act) : 0U;
    u32 pmin = (s_acq.periode_min == 0xFFFFFFFFU) ? 0U : s_acq.periode_min;
    u32 dmin = (s_acq.dnum_min    == 0xFFFFFFFFU) ? 0U : s_acq.dnum_min;
    echantillon_t d = s_acq.dernier;

    xil_printf("\r\n[r5_comm] t = %d s, liaison %s%s\r\n", (int)secondes, liaison_nom(),
               s_liaison_ok ? "" : " (ECHEC init)");
    xil_printf("  acquisition : %d reveils, %d echantillons, %d figes, %d incoherents, %d relus\r\n",
               (int)act, (int)s_acq.echantillons, (int)s_acq.figes, (int)s_acq.incoherents,
               (int)s_acq.relectures);
    xil_printf("  ecart num_pas : min %d, max %d, %d differents de %d\r\n",
               (int)dmin, (int)s_acq.dnum_max, (int)s_acq.dnum_hors, (int)DECIMATION_NOMINALE);
    xil_printf("  duree acquisition : max %d ns, moy %d ns ; periode : min %d us, max %d us\r\n",
               (int)(s_acq.duree_max * NS_PAR_CYCLE), (int)(moy * NS_PAR_CYCLE),
               (int)(pmin / (FREQ_R5_HZ / 1000000U)), (int)(s_acq.periode_max / (FREQ_R5_HZ / 1000000U)));
    xil_printf("  tampon : niveau %d, max %d / %d, pertes %d\r\n",
               (int)tampon_niveau(), (int)tampon_niveau_max(), (int)TAMPON_TAILLE, (int)tampon_pertes());
    xil_printf("  envoi : %d ok, %d echecs, duree max %d ns (attente de place dans la FIFO comprise,"
               " tache endormie)\r\n",
               (int)s_envoi.envoyes, (int)s_envoi.echecs, (int)(s_envoi.duree_max * NS_PAR_CYCLE));
    xil_printf("  consignes : %d acceptees, %d hors bornes, %d trames rejetees, compteur %d,"
               " derniere w* %d mrad/s T_L %d mN.m\r\n",
               (int)s_rx.acceptees, (int)s_rx.hors_bornes, (int)liaison_trames_rejetees(),
               (int)partage_lire_compteur_consignes(), (int)(s_rx.omega_L * 1000.0f),
               (int)(s_rx.couple * 1000.0f));
    xil_printf("  dernier : num_pas %d, i_a %d mA, w_m %d mrad/s, w_L %d mrad/s, rapport %d\r\n",
               (int)d.num_pas, (int)(d.i_a_A * 1000.0f), (int)(d.omega_m_rad_s * 1000.0f),
               (int)(d.omega_L_rad_s * 1000.0f), (int)partage_lire_rapport());
    liaison_diagnostic();
}

/* ===================================================================== Tâche d'envoi */
static void tache_envoi(void *p)
{
    (void)p;
    TickType_t prochain_bilan = xTaskGetTickCount() + pdMS_TO_TICKS(PERIODE_BILAN_MS);
    u32 secondes = 0U;

    for (;;) {
        echantillon_t e;
        while (tampon_retirer(&e) == 0) {
            u32 t0 = cycles();
            int r = s_liaison_ok ? liaison_envoyer(&e) : -1;
            u32 duree = cycles() - t0;
            if (r == 0) s_envoi.envoyes++; else s_envoi.echecs++;
            if (duree > s_envoi.duree_max) s_envoi.duree_max = duree;
        }
        /* Le bilan est affiché par CETTE tâche : en liaison série, il ne peut donc pas
         * couper une trame de données en deux. */
        if ((int32_t)(xTaskGetTickCount() - prochain_bilan) >= 0) {
            prochain_bilan += pdMS_TO_TICKS(PERIODE_BILAN_MS);
            secondes += PERIODE_BILAN_MS / 1000U;
            afficher_bilan(secondes);
        }
        vTaskDelay(1);                       /* revenir au prochain tick (1 ms) */
    }
}

/* ===================================================================== Tâche de réception */
static void tache_reception(void *p)
{
    (void)p;
    for (;;) {
        float w, tl;
        if (liaison_recevoir(&w, &tl) != 0) {
            continue;                        /* trame abîmée : déjà comptée */
        }
        /* Ces tests rejettent aussi NaN (toute comparaison avec NaN est fausse) et l'infini */
        if (w >= 0.0f && w <= OMEGA_L_MAX_RAD_S && tl >= 0.0f && tl <= COUPLE_MAX_N_M) {
            partage_ecrire_consignes(w, tl);
            s_rx.omega_L = w;
            s_rx.couple  = tl;
            s_rx.acceptees++;
        } else {
            s_rx.hors_bornes++;
        }
    }
}

/* ===================================================================== Démarrage */
static void tache_demarrage(void *p)
{
    (void)p;
    s_liaison_ok = (liaison_init() == 0);
    if (!s_liaison_ok) {
        xil_printf("[r5_comm] ERREUR : liaison %s non initialisee\r\n", liaison_nom());
    }
    CREER_TACHE("acquisition", tache_acquisition, PILE_ACQUISITION, PRIO_ACQUISITION);
    CREER_TACHE("envoi",       tache_envoi,       PILE_ENVOI,       PRIO_ENVOI);
    if (s_liaison_ok) {
        CREER_TACHE("reception", tache_reception, PILE_RECEPTION,   PRIO_RECEPTION);
    }
    vTaskDelete(NULL);
}

int main(void)
{
    compteur_cycles_init();
    xil_printf("\r\n==== r5_comm : R5 coeur 1, FreeRTOS + lwIP (GEI1093) ====\r\n");
    xil_printf("Memoire partagee 0x%08x, acquisition %d ms, tampon %d, liaison %s\r\n",
               (unsigned)MEM_PARTAGEE_BASE, (int)PERIODE_ACQUISITION_MS, (int)TAMPON_TAILLE,
               liaison_nom());

    if (partage_init() != 0) {
        xil_printf("ERREUR : region MPU de la memoire partagee non creee\r\n");
    }
    tampon_init();

    CREER_TACHE("demarrage", tache_demarrage, PILE_RECEPTION, PRIO_RECEPTION);
    vTaskStartScheduler();
    for (;;) {
    }
    return 0;
}
