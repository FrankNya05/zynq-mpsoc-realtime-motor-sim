/**
 * @file  config_r5_comm.h
 * @brief Réglages de l'application r5_comm (R5 cœur 1 : FreeRTOS + lwIP, liaison avec le PC).
 *
 * Contrat d'interface : docs/interfaces.md (mémoire partagée, trames, ports, décimation).
 * Toutes les valeurs ci-dessous en viennent ; ne les changer qu'avec l'équipe.
 */
#ifndef CONFIG_R5_COMM_H
#define CONFIG_R5_COMM_H

/* ---------------------------------------------------------------------------------------
 * Choix de la liaison avec le PC (une seule à la fois)
 *   0 : port série USB (UART0, 921 600 bauds, trames de Khady + pont_serie_udp.py sur le PC)
 *   1 : Ethernet UDP (GEM2, 192.168.1.10 -> 192.168.1.1, ports 5005 / 5006)
 * Tant que le correctif de la puce Ethernet (KSZ9131) n'est pas fait, garder 0.
 * -------------------------------------------------------------------------------------*/
#ifndef LIAISON_UDP
#define LIAISON_UDP              1
#endif

/* Délais RGMII internes de la puce Ethernet KSZ9131 (voir xemacpsif_physpeed.c) :
 *   0 = valeurs de mise sous tension (mesurées le 2026-12-19 : RXC_DLL 0x06D1 = délai actif,
 *       TXC_DLL 0x16D1 = délai contourné) ; 1 = délais RX et TX actifs ; 2 = aucun délai.
 * Le contrôleur GEM du Zynq UltraScale+ n'ajoute pas de délai : 1 est le réglage attendu. */
#define GEI1093_KSZ_DELAIS       1

/* ----- Acquisition (docs/interfaces.md : tâche de 1 ms, décimation 100) ----- */
#define PERIODE_ACQUISITION_MS   1U       /* 1 ms = 100 pas de 10 us                        */
#define DECIMATION_NOMINALE      100U     /* écart attendu entre deux num_pas successifs    */

/* ----- Tampon circulaire ----- */
#define TAMPON_TAILLE            1024U    /* puissance de 2 ; 1 024 échantillons = 1,024 s  */

/* ----- Bornes des consignes acceptées (mêmes valeurs que les cœurs qui les utilisent) ----- */
#define OMEGA_L_MAX_RAD_S        200.0f   /* R5 cœur 0 : OMEGA_MAX (main_integration.c)      */
#define COUPLE_MAX_N_M           50.0f    /* A53 : TL_MAX_N_M (main_integration.c)           */

/* ----- Réseau (docs/interfaces.md) : carte 192.168.1.10/24 (écrit dans liaison_udp.c) ----- */
#define IP_PC                    "192.168.1.1"
#define PORT_DONNEES             5005U    /* carte -> PC : '<Ifff' (16 octets)               */
#define PORT_CONSIGNES           5006U    /* PC -> carte : '<ff'   (8 octets)                */

/* ----- Port série (comm_serie.c de Khady, ps_r5_comm/pc/pont_serie_udp.py) ----- */
#define BAUDS_RAPIDE             921600U

/* ----- Tâches FreeRTOS (priorités : 0 = repos ... 7 = tâche des temporisateurs) -----
 * lwIP utilise 3 (tcpip) et 2 (réception des paquets). L'acquisition passe devant tout le
 * reste : c'est elle qui doit tomber pile toutes les 1 ms. */
#define PRIO_ACQUISITION         5
#define PRIO_RECEPTION           3
#define PRIO_ENVOI               2
#define PILE_ACQUISITION         512      /* en mots de 32 bits                              */
#define PILE_ENVOI               1024
#define PILE_RECEPTION           1024

/* ----- Bilan périodique sur la console ----- */
#define PERIODE_BILAN_MS         10000U

/* ----- Horloge du R5 (compteur de cycles) ----- */
#define FREQ_R5_HZ               500000000U   /* XPAR_PSU_CORTEXR5_1_CPU_CLK_FREQ_HZ         */
#define NS_PAR_CYCLE             2U

#endif
