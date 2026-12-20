/*
 * es_systeme.h — Entrées / sorties du R5 cœur 0 dans le système intégré.
 *
 * Adresses et formats : docs/interfaces.md.
 *   - FPGA <-> processeurs : registres AXI-Lite (lecture de IA, IL, NUM_PAS ; écriture de RAPPORT)
 *   - processeurs <-> processeurs : mémoire partagée en DDR (vitesses de l'A53, consigne du R5 cœur 1)
 */
#ifndef ES_SYSTEME_H
#define ES_SYSTEME_H

#include "xil_types.h"

/* Registres AXI-Lite du FPGA (adresse de base à confirmer avec le XSA final) */
#define FPGA_BASE         0x80000000U
#define REG_IA_BAS        0x00U   /* bits 31..0 de x_ia, figés au top_10us              */
#define REG_IA_HAUT       0x04U   /* bits 47..32 de x_ia, étendus en signe              */
#define REG_RAPPORT       0x10U   /* écriture : rapport cyclique 0..250                 */
#define REG_NUM_PAS       0x14U   /* compteur de top_10us                               */
#define REG_IL_BAS        0x18U   /* bits 31..0 de x_il_neg (= -i_Lb), figés au top_10us */
#define REG_IL_HAUT       0x1CU   /* bits 47..32 de x_il_neg, étendus en signe          */

/* Mémoire partagée (non cacheable sur tous les cœurs) */
#define MEM_PARTAGEE_BASE   0x07000000U
#define MEM_PARTAGEE_TAILLE 0x10000U      /* 64 Ko */

typedef struct {
    u32   num_pas;                 /* 0x00 : écrit par l'A53                 */
    float i_a_A;                   /* 0x04 : écrit par l'A53                 */
    float omega_m_rad_s;           /* 0x08 : écrit par l'A53                 */
    float omega_L_rad_s;           /* 0x0C : écrit par l'A53                 */
    u32   rapport;                 /* 0x10 : écrit par le R5 cœur 0 (nous)   */
    float consigne_omega_L_rad_s;  /* 0x14 : écrit par le R5 cœur 1          */
    float couple_resistif_N_m;     /* 0x18 : écrit par le R5 cœur 1          */
    u32   compteur_consignes;      /* 0x1C : écrit par le R5 cœur 1          */
} memoire_partagee_t;

/* Rend la mémoire partagée non cacheable pour ce cœur (à appeler une fois au démarrage). */
int   es_init(void);

/* Registres du FPGA */
float es_lire_ia(void);            /* courant d'induit [A]                          */
float es_lire_il_neg(void);        /* -i_Lb [A], tel que fourni par le FPGA          */
u32   es_lire_num_pas(void);
void  es_ecrire_rapport(u8 rapport);

/* Mémoire partagée */
void  es_lire_vitesses(float *omega_m, float *omega_L);   /* lecture cohérente (même num_pas) */
u32   es_lire_num_pas_a53(void);    /* num_pas publié par l'A53 (0 tant qu'il n'a pas fait de pas) */
u32   es_lire_compteur_consignes(void);
float es_lire_consigne(void);

#endif
