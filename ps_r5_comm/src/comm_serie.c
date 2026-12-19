/**
 * @file  comm_serie.c
 * @brief Liaison carte <-> PC par le port serie USB (COM3, 115200 bauds) - PLAN B de l'UDP.
 *
 * POURQUOI
 *   L'Ethernet de la carte ne fait pas encore passer de paquets. Le cable micro-USB du
 *   terminal (UART0) marche, lui. On y envoie donc les memes donnees que la trame UDP.
 *   Sur le PC, pont_serie_udp.py relit ces trames et les renvoie en UDP sur 127.0.0.1:5005 :
 *   l'interface d'Alliya marche sans aucun changement.
 *
 * FORMAT DES TRAMES (binaire, little-endian)
 *   Carte -> PC (donnees)   : 0xAA 0x55 | num_pas (u32) i_a (f32) omega_m (f32) omega_L (f32) | XOR
 *   PC -> carte (consignes) : 0xA5 0x5A | consigne_omega_L (f32) couple_resistif (f32)       | XOR
 *   XOR = ou-exclusif des octets de donnees (16 ou 8 octets). Une trame abimee est ignoree.
 *   Les messages texte (xil_printf) passent sur le meme port : le pont les affiche tels quels.
 *
 * CADENCE ET VITESSE DU PORT
 *   Comme en UDP : 1 trame par ms (1000 trames/s, num_pas + 100), donc l'interface compte
 *   les pertes correctement. Le tick FreeRTOS est de 10 ms : on envoie 10 trames par tick.
 *   1000 trames x 19 octets = 19 000 octets/s : trop pour 115200 bauds (11 500 octets/s).
 *   Au demarrage, on passe donc le port a 921600 bauds (92 000 octets/s, charge 21 %).
 *   Les messages de demarrage (FSBL, IP...) restent a 115200 ; ensuite tout est a 921600.
 *   => Le terminal Vitis doit etre ferme : c'est pont_serie_udp.py qui ouvre COM3.
 *
 * VERSION 1 : les valeurs viennent du meme modele fictif que le simulateur PC.
 * VERSION 2 : on lira la memoire partagee (blocs A53 et R5_0) a la place du modele.
 */
#include <string.h>
#include "xparameters.h"
#include "xuartps.h"
#include "xil_printf.h"
#include "FreeRTOS.h"
#include "task.h"
#include "comm_serie.h"

/* UART de la console (UART0 de la carte, celui du terminal Vitis) */
#ifdef STDOUT_BASEADDRESS
#define UART_BASE          STDOUT_BASEADDRESS
#else
#define UART_BASE          0xFF000000u      /* UART0 du Zynq UltraScale+ */
#endif

/* ----- Trames ----- */
#define ENTETE_DONNEES_1   0xAAu
#define ENTETE_DONNEES_2   0x55u
#define ENTETE_CONSIGNE_1  0xA5u
#define ENTETE_CONSIGNE_2  0x5Au
#define TAILLE_DONNEES     16u     /* '<Ifff' */
#define TAILLE_CONSIGNES   8u      /* '<ff'   */

/* ----- Vitesse du port serie ----- */
#define BAUDS_RAPIDE       921600u
#ifdef XPAR_XUARTPS_0_DEVICE_ID
#define UART_ID            XPAR_XUARTPS_0_DEVICE_ID
#else
#define UART_ID            0u
#endif

/* ----- Cadence (identique a la version UDP) ----- */
#define DECIMATION         100u    /* 1 trame tous les 100 pas de 10 us = 1 ms */
#if (configTICK_RATE_HZ >= 1000)
#define TRAMES_PAR_TICK    1u
#else
#define TRAMES_PAR_TICK    (1000u / configTICK_RATE_HZ)   /* 100 Hz -> 10 trames par tick */
#endif
#define DT_S               0.001f
#define TAU_S              0.3f
#define AFFICHAGE_CHAQUE   10000u  /* un message toutes les 10 000 trames (10 s) */

/* ----- Bornes des consignes (memes que la version UDP) ----- */
#define OMEGA_MAX          1000.0f
#define COUPLE_MAX         100.0f

#define PILE_TACHE         1024u
#define PRIO_TACHE         (tskIDLE_PRIORITY + 2u)

/* Consignes : ecrites par la tache de reception, lues par la tache d'envoi */
static volatile float    s_consigne_omega_L = 100.0f;
static volatile float    s_couple_resistif  = 5.0f;
static volatile uint32_t s_nb_consignes     = 0u;
static volatile uint32_t s_nb_rejets        = 0u;

static XUartPs s_uart;

static void tache_envoi(void *p);
static void tache_reception(void *p);

/* Passe le port serie a BAUDS_RAPIDE. Retourne 0 si c'est fait. */
static int passer_en_rapide(void)
{
    XUartPs_Config *cfg;

    xil_printf("R5 SERIE : passage du port a %d bauds (fermer le terminal Vitis, lancer pont_serie_udp.py)\r\n",
               (int)BAUDS_RAPIDE);
    /* Laisser partir le message avant de changer la vitesse */
    while (!(XUartPs_ReadReg(UART_BASE, XUARTPS_SR_OFFSET) & XUARTPS_SR_TXEMPTY)) {
    }

    cfg = XUartPs_LookupConfig(UART_ID);
    if (cfg == NULL || cfg->BaseAddress != UART_BASE) {
        return -1;
    }
    if (XUartPs_CfgInitialize(&s_uart, cfg, cfg->BaseAddress) != XST_SUCCESS) {
        return -1;
    }
    if (XUartPs_SetBaudRate(&s_uart, BAUDS_RAPIDE) != XST_SUCCESS) {
        return -1;
    }
    return 0;
}

void comm_serie_demarrer(void)
{
    if (passer_en_rapide() != 0) {
        xil_printf("R5 SERIE : ERREUR changement de vitesse, liaison non demarree\r\n");
        return;
    }
    xil_printf("R5 SERIE : port a %d bauds\r\n", (int)BAUDS_RAPIDE);
    xTaskCreate(tache_envoi,     "serie_tx", PILE_TACHE, NULL, PRIO_TACHE, NULL);
    xTaskCreate(tache_reception, "serie_rx", PILE_TACHE, NULL, PRIO_TACHE, NULL);
}

static uint8_t calcul_xor(const uint8_t *d, uint32_t n)
{
    uint8_t x = 0u;
    uint32_t i;
    for (i = 0u; i < n; i++) {
        x ^= d[i];
    }
    return x;
}

/* Envoie une trame de donnees d'un seul bloc : on suspend l'ordonnanceur pour qu'aucun
 * xil_printf d'une autre tache ne vienne s'intercaler au milieu (les interruptions restent actives). */
static void envoyer_trame(const uint8_t *donnees)
{
    uint32_t i;
    vTaskSuspendAll();
    XUartPs_SendByte(UART_BASE, ENTETE_DONNEES_1);
    XUartPs_SendByte(UART_BASE, ENTETE_DONNEES_2);
    for (i = 0u; i < TAILLE_DONNEES; i++) {
        XUartPs_SendByte(UART_BASE, donnees[i]);
    }
    XUartPs_SendByte(UART_BASE, calcul_xor(donnees, TAILLE_DONNEES));
    (void)xTaskResumeAll();
}

/* Tache d'envoi : 10 trames par tick de 10 ms, soit 1 trame par ms */
static void tache_envoi(void *p)
{
    uint8_t  trame[TAILLE_DONNEES];
    uint32_t num_pas = 0u, envoyees = 0u, k;
    float omega_L = 0.0f, omega_m, i_a, consigne, couple, ecart, reference;
    TickType_t reveil;
    (void)p;

    xil_printf("R5 SERIE : envoi des donnees, %d trames par tick (1000 trames/s)\r\n",
               (int)TRAMES_PAR_TICK);

    reveil = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&reveil, 1);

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

            memcpy(&trame[0],  &num_pas, 4);
            memcpy(&trame[4],  &i_a,     4);
            memcpy(&trame[8],  &omega_m, 4);
            memcpy(&trame[12], &omega_L, 4);
            envoyer_trame(trame);

            num_pas += DECIMATION;
            envoyees++;
        }

        if ((envoyees % AFFICHAGE_CHAQUE) == 0u) {
            xil_printf("R5 SERIE : %d trames envoyees, consignes recues = %d, rejetees = %d\r\n",
                       (int)envoyees, (int)s_nb_consignes, (int)s_nb_rejets);
        }
    }
}

/* Tache de reception : lit les octets arrives sur le port serie et reconnait les trames de consigne.
 * Petite machine a etats : entete 1 -> entete 2 -> 8 octets -> XOR. */
static void tache_reception(void *p)
{
    uint8_t  tampon[TAILLE_CONSIGNES];
    uint32_t etat = 0u, n = 0u;
    uint8_t  octet;
    float    consigne, couple;
    (void)p;

    for (;;) {
        /* Vider tout ce qui est arrive, puis dormir un tick (le FIFO de l'UART fait 64 octets) */
        while (XUartPs_IsReceiveData(UART_BASE)) {
            octet = XUartPs_RecvByte(UART_BASE);
            switch (etat) {
            case 0u:
                etat = (octet == ENTETE_CONSIGNE_1) ? 1u : 0u;
                break;
            case 1u:
                if (octet == ENTETE_CONSIGNE_2) {
                    etat = 2u;
                    n = 0u;
                } else {
                    etat = (octet == ENTETE_CONSIGNE_1) ? 1u : 0u;
                }
                break;
            case 2u:
                tampon[n++] = octet;
                if (n == TAILLE_CONSIGNES) {
                    etat = 3u;
                }
                break;
            default: /* 3u : octet de controle */
                etat = 0u;
                if (octet != calcul_xor(tampon, TAILLE_CONSIGNES)) {
                    s_nb_rejets++;
                    break;
                }
                memcpy(&consigne, &tampon[0], 4);
                memcpy(&couple,   &tampon[4], 4);
                /* Refuser les valeurs absurdes (ou NaN : la comparaison est alors fausse) */
                if (!(consigne >= -OMEGA_MAX && consigne <= OMEGA_MAX) ||
                    !(couple   >= -COUPLE_MAX && couple  <= COUPLE_MAX)) {
                    s_nb_rejets++;
                    break;
                }
                taskENTER_CRITICAL();
                s_consigne_omega_L = consigne;
                s_couple_resistif  = couple;
                taskEXIT_CRITICAL();
                s_nb_consignes++;
                xil_printf("R5 SERIE : consigne recue w_L = %d rad/s, T_L = %d N.m\r\n",
                           (int)consigne, (int)couple);
                break;
            }
        }
        vTaskDelay(1);
    }
}
