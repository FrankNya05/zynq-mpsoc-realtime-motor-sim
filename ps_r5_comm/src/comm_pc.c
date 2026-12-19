/**
 * @file  comm_pc.c
 * @brief R5 coeur 1 : envoi des trames de donnees au PC et reception des consignes (UDP).
 *
 * VERSION 1 (test de la liaison carte <-> PC)
 *   Les valeurs envoyees viennent d'un petit modele fictif (premier ordre), le meme que
 *   ps_r5_comm/sim/simulateur_carte.py. L'interface d'Alliya doit donc marcher telle quelle.
 *   Version 2 : on remplacera ce modele par la lecture de la memoire partagee (blocs A53 et R5_0).
 *
 * CADENCE
 *   Une trame tous les 100 pas de 10 us, soit 1 trame par ms (1000 trames/s).
 *   Le tick FreeRTOS du BSP est de 100 Hz (10 ms) : a chaque tick, on envoie donc
 *   10 trames d'un coup, chacune avec num_pas + 100. Le PC recoit bien 1000 trames/s.
 */
#include <string.h>
#include "lwip/sockets.h"
#include "lwipopts.h"
#include "xil_printf.h"
#include "FreeRTOS.h"
#include "task.h"
#include "comm_pc.h"

/* ----- Parametres reseau (docs/interfaces.md) ----- */
#define IP_PC              "192.168.1.1"
#define PORT_DONNEES       5005
#define PORT_CONSIGNES     5006
#define TAILLE_DONNEES     16      /* '<Ifff' */
#define TAILLE_CONSIGNES   8       /* '<ff'   */

/* ----- Cadence ----- */
#define DECIMATION         100u    /* 1 trame tous les 100 pas de 10 us = 1 ms */
#if (configTICK_RATE_HZ >= 1000)
#define TRAMES_PAR_TICK    1u
#else
#define TRAMES_PAR_TICK    (1000u / configTICK_RATE_HZ)   /* 100 Hz -> 10 trames par tick */
#endif
#define AFFICHAGE_CHAQUE   5000u   /* un message console toutes les 5000 trames (5 s) */

/* ----- Modele fictif (comme le simulateur PC) ----- */
#define DT_S               0.001f  /* 1 ms entre deux trames */
#define TAU_S              0.3f    /* constante de temps de la vitesse */

#define PILE_TACHE         2048

/* Consignes recues du PC : ecrites par la tache de reception, lues par la tache d'envoi */
static volatile float    s_consigne_omega_L = 100.0f;   /* rad/s, valeur de depart */
static volatile float    s_couple_resistif  = 5.0f;     /* N.m */
static volatile uint32_t s_nb_consignes     = 0u;

static void tache_envoi(void *p);
static void tache_reception(void *p);

void comm_pc_demarrer(void)
{
    sys_thread_new("udp_tx", tache_envoi, NULL, PILE_TACHE, DEFAULT_THREAD_PRIO);
    sys_thread_new("udp_rx", tache_reception, NULL, PILE_TACHE, DEFAULT_THREAD_PRIO);
}

/* Tache d'envoi : toutes les 1 ms (10 trames par tick de 10 ms) vers IP_PC:5005 */
static void tache_envoi(void *p)
{
    int sock;
    struct sockaddr_in pc;
    uint8_t  trame[TAILLE_DONNEES];
    uint32_t num_pas = 0u;
    uint32_t envoyees = 0u, erreurs = 0u, prochain_affichage = AFFICHAGE_CHAQUE;
    float omega_L = 0.0f, omega_m, i_a, consigne, couple, ecart, reference;
    uint32_t k;
    TickType_t reveil;
    (void)p;

    sock = lwip_socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) {
        xil_printf("R5 UDP : ERREUR creation socket d'envoi\r\n");
        vTaskDelete(NULL);
        return;
    }
    memset(&pc, 0, sizeof(pc));
    pc.sin_family      = AF_INET;
    pc.sin_port        = htons(PORT_DONNEES);
    pc.sin_addr.s_addr = inet_addr(IP_PC);

    xil_printf("R5 UDP : envoi des donnees vers %s:%d, %d trames par tick\r\n",
               IP_PC, PORT_DONNEES, (int)TRAMES_PAR_TICK);

    reveil = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&reveil, 1);          /* un tick, sans derive */

        /* Lire les deux consignes ensemble (coherentes) */
        taskENTER_CRITICAL();
        consigne = s_consigne_omega_L;
        couple   = s_couple_resistif;
        taskEXIT_CRITICAL();

        for (k = 0u; k < TRAMES_PAR_TICK; k++) {
            /* Modele fictif : la vitesse rejoint la consigne, le courant suit le couple */
            omega_L  += (consigne - omega_L) * (DT_S / TAU_S);
            omega_m   = omega_L;
            ecart     = consigne - omega_L;
            reference = (consigne < 0.0f) ? -consigne : consigne;
            if (reference < 1.0f) {
                reference = 1.0f;
            }
            i_a = 2.0f * couple + 5.0f * ecart / reference;

            /* Trame '<Ifff' : le R5 est little-endian, on copie les octets tels quels */
            memcpy(&trame[0],  &num_pas, 4);
            memcpy(&trame[4],  &i_a,     4);
            memcpy(&trame[8],  &omega_m, 4);
            memcpy(&trame[12], &omega_L, 4);

            if (lwip_sendto(sock, trame, TAILLE_DONNEES, 0,
                            (struct sockaddr *)&pc, sizeof(pc)) == TAILLE_DONNEES) {
                envoyees++;
            } else {
                erreurs++;
            }
            num_pas += DECIMATION;
        }

        if (envoyees >= prochain_affichage) {
            prochain_affichage += AFFICHAGE_CHAQUE;
            xil_printf("R5 UDP : %d trames envoyees, %d erreurs, w_L = %d rad/s, consignes recues = %d\r\n",
                       (int)envoyees, (int)erreurs, (int)omega_L, (int)s_nb_consignes);
        }
    }
}

/* Tache de reception : attend les consignes du PC sur le port 5006 */
static void tache_reception(void *p)
{
    int sock, n;
    struct sockaddr_in local;
    uint8_t tampon[32];
    float consigne, couple;
    uint32_t rejets = 0u;
    (void)p;

    sock = lwip_socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) {
        xil_printf("R5 UDP : ERREUR creation socket de reception\r\n");
        vTaskDelete(NULL);
        return;
    }
    memset(&local, 0, sizeof(local));
    local.sin_family      = AF_INET;
    local.sin_port        = htons(PORT_CONSIGNES);
    local.sin_addr.s_addr = INADDR_ANY;
    if (lwip_bind(sock, (struct sockaddr *)&local, sizeof(local)) < 0) {
        xil_printf("R5 UDP : ERREUR bind du port %d\r\n", PORT_CONSIGNES);
        vTaskDelete(NULL);
        return;
    }
    xil_printf("R5 UDP : consignes attendues sur le port %d\r\n", PORT_CONSIGNES);

    for (;;) {
        n = lwip_recvfrom(sock, tampon, sizeof(tampon), 0, NULL, NULL);   /* bloquant */
        if (n != TAILLE_CONSIGNES) {
            rejets++;                          /* mauvaise taille : trame ignoree */
            continue;
        }
        memcpy(&consigne, &tampon[0], 4);
        memcpy(&couple,   &tampon[4], 4);

        /* Bornes de securite (une valeur NaN echoue aussi ces tests) */
        if ((consigne >= -1000.0f) && (consigne <= 1000.0f) &&
            (couple   >= -100.0f)  && (couple   <= 100.0f)) {
            taskENTER_CRITICAL();
            s_consigne_omega_L = consigne;
            s_couple_resistif  = couple;
            s_nb_consignes++;
            taskEXIT_CRITICAL();
            xil_printf("R5 UDP : consigne recue w_L = %d rad/s, T_L = %d mN.m\r\n",
                       (int)consigne, (int)(couple * 1000.0f));
        } else {
            rejets++;
            xil_printf("R5 UDP : consigne hors bornes rejetee (%d rejets)\r\n", (int)rejets);
        }
    }
}
