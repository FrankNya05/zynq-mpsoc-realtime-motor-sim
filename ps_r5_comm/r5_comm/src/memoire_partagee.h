/**
 * @file  memoire_partagee.h
 * @brief Mémoire partagée entre l'A53, le R5 cœur 0 et le R5 cœur 1 (vue du R5 cœur 1).
 *
 * Contrat : docs/interfaces.md, section « Carte mémoire partagée ». Même disposition que
 *   - es_systeme.h      (R5 cœur 0, Frank, branche integration/systeme)
 *   - main_integration.c (A53, Fulbert, branche a53/integration-fpga)
 *
 * Règle : un seul écrivain par champ. Le R5 cœur 1 écrit uniquement les 3 derniers champs.
 *
 * Préfixe partage_ (et non memp_) : lwIP définit déjà memp_init() pour ses réserves de mémoire.
 */
#ifndef MEMOIRE_PARTAGEE_H
#define MEMOIRE_PARTAGEE_H

#include <stddef.h>
#include "xil_types.h"
#include "tampon_circulaire.h"      /* echantillon_t */

#define MEM_PARTAGEE_BASE    0x07000000U
#define MEM_PARTAGEE_TAILLE  0x10000U       /* 64 Ko : puissance de 2, alignée (exigé par le MPU) */

typedef struct {
    volatile u32   num_pas;                 /* 0x00 : A53 (écrit en dernier, après un dmb)  */
    volatile float i_a_A;                   /* 0x04 : A53                                    */
    volatile float omega_m_rad_s;           /* 0x08 : A53                                    */
    volatile float omega_L_rad_s;           /* 0x0C : A53                                    */
    volatile u32   rapport;                 /* 0x10 : R5 cœur 0                              */
    volatile float consigne_omega_L_rad_s;  /* 0x14 : R5 cœur 1 (nous)                       */
    volatile float couple_resistif_N_m;     /* 0x18 : R5 cœur 1 (nous)                       */
    volatile u32   compteur_consignes;      /* 0x1C : R5 cœur 1 (nous), écrit en dernier     */
} memoire_partagee_t;

/* Vérifications à la compilation : un décalage faux casserait l'échange sans aucun message */
_Static_assert(offsetof(memoire_partagee_t, i_a_A)                  == 0x04U, "decalage i_a_A");
_Static_assert(offsetof(memoire_partagee_t, omega_L_rad_s)          == 0x0CU, "decalage omega_L");
_Static_assert(offsetof(memoire_partagee_t, rapport)                == 0x10U, "decalage rapport");
_Static_assert(offsetof(memoire_partagee_t, consigne_omega_L_rad_s) == 0x14U, "decalage consigne");
_Static_assert(offsetof(memoire_partagee_t, couple_resistif_N_m)    == 0x18U, "decalage couple");
_Static_assert(offsetof(memoire_partagee_t, compteur_consignes)     == 0x1CU, "decalage compteur");
_Static_assert(sizeof(memoire_partagee_t)                           == 0x20U, "taille structure");

/* Rend la zone non cacheable pour ce cœur. À appeler une fois, avant le démarrage des tâches.
 * Retourne 0 si c'est fait. */
int  partage_init(void);

/* Lit un échantillon cohérent (num_pas, i_a, omega_m, omega_L) écrit par l'A53.
 * Retourne le nombre de lectures faites (1 à 3), ou 0 si les 3 essais ont été incohérents. */
int  partage_lire_echantillon(echantillon_t *e);

/* Rapport cyclique recopié par le R5 cœur 0 (pour information). */
u32  partage_lire_rapport(void);

/* Publie une nouvelle consigne : les deux valeurs d'abord, puis compteur_consignes + 1. */
void partage_ecrire_consignes(float omega_L_rad_s, float couple_N_m);

/* Valeur courante du compteur (pour le bilan). */
u32  partage_lire_compteur_consignes(void);

#endif
