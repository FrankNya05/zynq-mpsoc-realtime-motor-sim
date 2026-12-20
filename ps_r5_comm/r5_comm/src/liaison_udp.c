/**
 * @file  liaison_udp.c
 * @brief Liaison carte <-> PC en UDP sur l'Ethernet (GEM2), compilée si LIAISON_UDP == 1.
 *
 * docs/interfaces.md :
 *   carte 192.168.1.10/24, PC 192.168.1.1
 *   données   carte -> PC:5005, 1 datagramme de 16 octets '<Ifff' par échantillon (1 000/s)
 *   consignes PC -> carte:5006, 1 datagramme de 8 octets '<ff'
 * UDP : pas de connexion ni de retransmission, donc aucun retard ajouté ; un point
 * d'affichage perdu est sans conséquence (num_pas permet au PC de compter les pertes).
 *
 * Mise en route du réseau : même séquence que le modèle Xilinx « FreeRTOS lwIP Echo Server »
 * (lwip_init, xemac_add, netif_set_up, tâche xemacif_input_thread).
 * La puce Ethernet de la ZUBoard (Microchip KSZ9131) demande un correctif du BSP
 * (délais RGMII) : sans lui, l'initialisation passe mais aucun paquet ne circule.
 */
#include "config_r5_comm.h"

#if LIAISON_UDP

#include <string.h>
#include "xparameters.h"
#include "xil_printf.h"
#include "FreeRTOS.h"
#include "task.h"
#include "lwipopts.h"
#include "lwip/init.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "netif/xadapter.h"
#include "platform_config.h"        /* PLATFORM_EMAC_BASEADDR = GEM2 (0xFF0D0000) */
#include "xil_io.h"
#include "xemacps_hw.h"
#include "liaison_pc.h"

#define PILE_RESEAU 1024

static struct netif       s_netif;
static int                s_sock_tx = -1;   /* envoi des données (tâche d'envoi seulement)       */
static int                s_sock_rx = -1;   /* réception des consignes (tâche de réception seulement) */
static struct sockaddr_in s_pc;
static volatile unsigned  s_rejets;

const char *liaison_nom(void)             { return "UDP"; }
unsigned    liaison_trames_rejetees(void) { return s_rejets; }

/* Compteurs statistiques du GEM2 : remis à zéro à chaque lecture, donc valeurs depuis le
 * bilan précédent. Ils disent de quel côté le lien Ethernet est coupé :
 *   émises > 0 et reçues = 0, erreurs = 0  -> rien n'arrive au GEM (PC, câble, PHY, broches)
 *   reçues = 0 mais erreurs FCS / symbole > 0 -> les trames arrivent abîmées (délais RGMII)
 *   reçues > 0                              -> le lien matériel marche dans les deux sens */
void liaison_diagnostic(void)
{
    UINTPTR b = PLATFORM_EMAC_BASEADDR;
    u32 tx   = Xil_In32(b + XEMACPS_TXCNT_OFFSET);
    u32 rx   = Xil_In32(b + XEMACPS_RXCNT_OFFSET);
    u32 fcs  = Xil_In32(b + XEMACPS_RXFCSCNT_OFFSET);
    u32 lng  = Xil_In32(b + XEMACPS_RXLENGTHCNT_OFFSET);
    u32 sym  = Xil_In32(b + XEMACPS_RXSYMBCNT_OFFSET);
    u32 aln  = Xil_In32(b + XEMACPS_RXALIGNCNT_OFFSET);
    u32 res  = Xil_In32(b + XEMACPS_RXRESERRCNT_OFFSET);
    u32 ovr  = Xil_In32(b + XEMACPS_RXORCNT_OFFSET);
    u32 cfg  = Xil_In32(b + XEMACPS_NWCFG_OFFSET);
    const char *vit = (cfg & XEMACPS_NWCFG_1000_MASK) ? "1000" :
                      (cfg & XEMACPS_NWCFG_100_MASK)  ? "100"  : "10";

    xil_printf("  GEM2 (depuis le bilan precedent) : %d trames emises, %d recues, vitesse %s Mbit/s\r\n",
               (int)tx, (int)rx, vit);
    xil_printf("  GEM2 erreurs de reception : FCS %d, symbole %d, alignement %d, longueur %d,"
               " ressources %d, debordement %d\r\n",
               (int)fcs, (int)sym, (int)aln, (int)lng, (int)res, (int)ovr);
}

int liaison_init(void)
{
    unsigned char mac[] = { 0x00, 0x0a, 0x35, 0x00, 0x01, 0x02 };
    ip_addr_t ip, masque, passerelle;

    lwip_init();                            /* lance aussi la tâche tcpip (mode socket) */

    IP4_ADDR(&ip,         192, 168, 1, 10);
    IP4_ADDR(&masque,     255, 255, 255, 0);
    IP4_ADDR(&passerelle, 192, 168, 1, 1);
    xil_printf("[r5_comm] liaison UDP : carte 192.168.1.10, PC %s, donnees :%d, consignes :%d\r\n",
               IP_PC, (int)PORT_DONNEES, (int)PORT_CONSIGNES);

    if (xemac_add(&s_netif, &ip, &masque, &passerelle, mac, PLATFORM_EMAC_BASEADDR) == NULL) {
        xil_printf("[r5_comm] ERREUR xemac_add (interface GEM2)\r\n");
        return -1;
    }
    netif_set_default(&s_netif);
    netif_set_up(&s_netif);
    sys_thread_new("xemacif_input", (void (*)(void *))xemacif_input_thread, &s_netif,
                   PILE_RESEAU, DEFAULT_THREAD_PRIO);

    /* Socket d'envoi : destination fixe, le PC du contrat */
    s_sock_tx = socket(AF_INET, SOCK_DGRAM, 0);
    memset(&s_pc, 0, sizeof s_pc);
    s_pc.sin_family      = AF_INET;
    s_pc.sin_port        = htons(PORT_DONNEES);
    s_pc.sin_addr.s_addr = inet_addr(IP_PC);

    /* Socket de réception : écoute sur le port des consignes */
    struct sockaddr_in moi;
    s_sock_rx = socket(AF_INET, SOCK_DGRAM, 0);
    memset(&moi, 0, sizeof moi);
    moi.sin_family      = AF_INET;
    moi.sin_port        = htons(PORT_CONSIGNES);
    moi.sin_addr.s_addr = htonl(INADDR_ANY);

    if (s_sock_tx < 0 || s_sock_rx < 0 ||
        bind(s_sock_rx, (struct sockaddr *)&moi, sizeof moi) < 0) {
        xil_printf("[r5_comm] ERREUR creation des sockets UDP\r\n");
        return -1;
    }
    return 0;
}

int liaison_envoyer(const echantillon_t *e)
{
    int n = sendto(s_sock_tx, e, sizeof *e, 0, (struct sockaddr *)&s_pc, sizeof s_pc);
    return (n == (int)sizeof *e) ? 0 : -1;
}

int liaison_recevoir(float *omega_L_rad_s, float *couple_N_m)
{
    unsigned char t[16];                    /* plus grand que 8 : détecte les trames trop longues */
    int n = recvfrom(s_sock_rx, t, sizeof t, 0, NULL, NULL);
    if (n != 8) {
        s_rejets++;
        return -1;
    }
    memcpy(omega_L_rad_s, &t[0], 4);
    memcpy(couple_N_m,    &t[4], 4);
    return 0;
}

#endif /* LIAISON_UDP */
