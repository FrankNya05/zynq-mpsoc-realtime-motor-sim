/**
 * @file  liaison_serie.c
 * @brief Liaison carte <-> PC par le port série USB (UART0), compilée si LIAISON_UDP == 0.
 *
 * Reprend le format validé par Khady (ps_r5_comm/src/comm_serie.c) pour que
 * ps_r5_comm/pc/pont_serie_udp.py fonctionne sans changement :
 *   carte -> PC : 0xAA 0x55 | num_pas (u32) i_a (f32) omega_m (f32) omega_L (f32) | XOR
 *   PC -> carte : 0xA5 0x5A | omega_L* (f32) T_L (f32)                            | XOR
 *   XOR = ou-exclusif des octets utiles (16 ou 8). Trame abîmée : ignorée.
 * Débit : 1 000 trames/s x 19 octets = 19 000 octets/s. À 115 200 bauds (11 520 octets/s)
 * c'est impossible ; à 921 600 bauds (92 160 octets/s) la charge est de 21 %.
 * Après le passage à 921 600 bauds, fermer Tera Term : c'est le pont qui ouvre le port COM.
 */
#include "config_r5_comm.h"

#if !LIAISON_UDP

#include <string.h>
#include "xparameters.h"
#include "xuartps.h"
#include "xil_printf.h"
#include "FreeRTOS.h"
#include "task.h"
#include "liaison_pc.h"

#define UART_BASE           STDOUT_BASEADDRESS      /* UART0 : 0xFF000000 */
#define UART_ID             XPAR_XUARTPS_0_DEVICE_ID

#define ENTETE_DONNEES_1    0xAAU
#define ENTETE_DONNEES_2    0x55U
#define ENTETE_CONSIGNE_1   0xA5U
#define ENTETE_CONSIGNE_2   0x5AU
#define TAILLE_DONNEES      16U
#define TAILLE_CONSIGNES    8U
#define TAILLE_TRAME        (2U + TAILLE_DONNEES + 1U)            /* 19 octets */
#define FIFO_TX             64U                                    /* FIFO d'émission de l'UART */
/* Seuil TTRIG : le bit SR_TTRIG vaut 1 quand la FIFO contient >= SEUIL octets.
 * Bit à 0 <=> au moins FIFO_TX - SEUIL + 1 = 20 places libres : une trame entière tient. */
#define SEUIL_TTRIG         (FIFO_TX - TAILLE_TRAME)               /* 45 */

static XUartPs           s_uart;
static volatile unsigned s_rejets;

static u8 calcul_xor(const u8 *d, u32 n)
{
    u8 x = 0U;
    for (u32 i = 0U; i < n; i++) {
        x ^= d[i];
    }
    return x;
}

const char *liaison_nom(void)            { return "SERIE"; }
unsigned    liaison_trames_rejetees(void) { return s_rejets; }
void        liaison_diagnostic(void)      { }

int liaison_init(void)
{
    xil_printf("[r5_comm] liaison SERIE : passage a %d bauds. Fermer Tera Term, lancer\r\n"
               "          python pont_serie_udp.py --port COMx  (ps_r5_comm/pc)\r\n",
               (int)BAUDS_RAPIDE);
    /* Laisser partir le message à 115 200 bauds avant de changer la vitesse */
    while ((XUartPs_ReadReg(UART_BASE, XUARTPS_SR_OFFSET) & XUARTPS_SR_TXEMPTY) == 0U) {
    }
    XUartPs_Config *cfg = XUartPs_LookupConfig(UART_ID);
    if (cfg == NULL || cfg->BaseAddress != UART_BASE) {
        return -1;
    }
    if (XUartPs_CfgInitialize(&s_uart, cfg, cfg->BaseAddress) != XST_SUCCESS) {
        return -1;
    }
    if (XUartPs_SetBaudRate(&s_uart, BAUDS_RAPIDE) != XST_SUCCESS) {
        return -1;
    }
    XUartPs_WriteReg(UART_BASE, XUARTPS_TXWM_OFFSET, SEUIL_TTRIG);
    xil_printf("[r5_comm] port serie a %d bauds\r\n", (int)BAUDS_RAPIDE);
    return 0;
}

int liaison_envoyer(const echantillon_t *e)
{
    u8 d[TAILLE_DONNEES];
    memcpy(d, e, TAILLE_DONNEES);          /* R5 little-endian : octets déjà dans l'ordre '<Ifff' */
    u8 x = calcul_xor(d, TAILLE_DONNEES);

    /* Attendre (sans bloquer les autres tâches) que la FIFO ait la place d'une trame entière.
     * Sans cela, juste après le bilan texte, la FIFO est pleine et l'écriture de la trame
     * attendait ~205 us ordonnanceur suspendu (19 octets x 10,85 us), ce qui pouvait
     * retarder la tâche d'acquisition (mesure du 2026-12-19 : envoi max 205 090 ns). */
    while ((XUartPs_ReadReg(UART_BASE, XUARTPS_SR_OFFSET) & XUARTPS_SR_TTRIG) != 0U) {
        vTaskDelay(1);
    }

    /* Trame d'un seul bloc : l'ordonnanceur est suspendu pour qu'aucune autre tâche de ce
     * cœur n'écrive au milieu. Les interruptions (tick) restent actives. La place est
     * garantie dans la FIFO : la suspension ne dure que les 19 écritures de registre. */
    vTaskSuspendAll();
    XUartPs_SendByte(UART_BASE, ENTETE_DONNEES_1);
    XUartPs_SendByte(UART_BASE, ENTETE_DONNEES_2);
    for (u32 i = 0U; i < TAILLE_DONNEES; i++) {
        XUartPs_SendByte(UART_BASE, d[i]);
    }
    XUartPs_SendByte(UART_BASE, x);
    (void)xTaskResumeAll();
    return 0;
}

int liaison_recevoir(float *omega_L_rad_s, float *couple_N_m)
{
    u8  t[TAILLE_CONSIGNES];
    u32 n = 0U;
    int etat = 0;                          /* 0 : attend 0xA5 ; 1 : attend 0x5A ; 2 : données ; 3 : XOR */

    for (;;) {
        if (!XUartPs_IsReceiveData(UART_BASE)) {
            vTaskDelay(1);                 /* rien reçu : revenir au prochain tick (1 ms) */
            continue;
        }
        u8 o = XUartPs_RecvByte(UART_BASE);
        switch (etat) {
        case 0:
            if (o == ENTETE_CONSIGNE_1) etat = 1;
            break;
        case 1:
            if (o == ENTETE_CONSIGNE_2)      { etat = 2; n = 0U; }
            else if (o != ENTETE_CONSIGNE_1) { etat = 0; }
            break;
        case 2:
            t[n++] = o;
            if (n == TAILLE_CONSIGNES) etat = 3;
            break;
        default:
            if (o == calcul_xor(t, TAILLE_CONSIGNES)) {
                memcpy(omega_L_rad_s, &t[0], 4);
                memcpy(couple_N_m,    &t[4], 4);
                return 0;
            }
            s_rejets++;
            return -1;
        }
    }
}

#endif /* !LIAISON_UDP */
