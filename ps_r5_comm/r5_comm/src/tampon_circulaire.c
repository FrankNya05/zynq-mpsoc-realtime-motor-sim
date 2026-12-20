/**
 * @file  tampon_circulaire.c
 * @brief Tampon circulaire un producteur / un consommateur (voir tampon_circulaire.h).
 *
 * s_tete  : nombre total d'échantillons déposés (écrit seulement par le producteur)
 * s_queue : nombre total d'échantillons retirés (écrit seulement par le consommateur)
 * niveau = s_tete - s_queue (arithmétique modulo 2^32 : correct même après débordement).
 * Case utilisée : indice & (TAMPON_TAILLE - 1), d'où la taille en puissance de 2.
 */
#include "tampon_circulaire.h"
#include "config_r5_comm.h"
#include "xpseudo_asm.h"            /* dmb() : barrière mémoire + barrière du compilateur */

_Static_assert((TAMPON_TAILLE & (TAMPON_TAILLE - 1U)) == 0U, "TAMPON_TAILLE : puissance de 2");

#define MASQUE_INDICE (TAMPON_TAILLE - 1U)

static echantillon_t s_cases[TAMPON_TAILLE];
static volatile u32  s_tete;
static volatile u32  s_queue;
static volatile u32  s_pertes;
static volatile u32  s_niveau_max;

void tampon_init(void)
{
    s_tete = 0U;
    s_queue = 0U;
    s_pertes = 0U;
    s_niveau_max = 0U;
}

int tampon_deposer(const echantillon_t *e)
{
    u32 tete   = s_tete;
    u32 niveau = tete - s_queue;

    if (niveau >= TAMPON_TAILLE) {
        s_pertes = s_pertes + 1U;
        return -1;
    }
    s_cases[tete & MASQUE_INDICE] = *e;
    dmb();                          /* la case est complète AVANT d'être publiée */
    s_tete = tete + 1U;

    if (niveau + 1U > s_niveau_max) {
        s_niveau_max = niveau + 1U;
    }
    return 0;
}

int tampon_retirer(echantillon_t *e)
{
    u32 queue = s_queue;

    if (s_tete == queue) {
        return -1;
    }
    dmb();                          /* lire la case APRÈS avoir vu l'indice qui la publie */
    *e = s_cases[queue & MASQUE_INDICE];
    dmb();                          /* la case est copiée AVANT d'être rendue au producteur */
    s_queue = queue + 1U;
    return 0;
}

u32 tampon_niveau(void)     { return s_tete - s_queue; }
u32 tampon_niveau_max(void) { return s_niveau_max; }
u32 tampon_pertes(void)     { return s_pertes; }
