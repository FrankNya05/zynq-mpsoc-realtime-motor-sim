/******************************************************************************
*
* Copyright (C) 2009 - 2014 Xilinx, Inc.  All rights reserved.
*
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to deal
* in the Software without restriction, including without limitation the rights
* to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
* copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* Use of the Software is limited solely to applications:
* (a) running on a Xilinx device, or
* (b) that interact with a Xilinx device through a bus or interconnect.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
* XILINX  BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
* WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF
* OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
* SOFTWARE.
*
* Except as contained in this notice, the name of the Xilinx shall not be used
* in advertising or otherwise to promote the sale, use or other dealings in
* this Software without prior written authorization from Xilinx.
*
******************************************************************************/

/*
 * helloworld.c: simple test application
 *
 * This application configures UART 16550 to baud rate 9600.
 * PS7 UART (Zynq) is not initialized by this application, since
 * bootrom/bsp configures it to baud rate 115200
 *
 * ------------------------------------------------
 * | UART TYPE   BAUD RATE                        |
 * ------------------------------------------------
 *   uartns550   9600
 *   uartlite    Configurable only in HW design
 *   ps7_uart    115200 (configured by bootrom/bsp)
 */





#include <stdio.h>
#include <stdint.h>

#include "platform.h"
#include "xtime_l.h"

#include "mechanical_model.h"
#include "mechanical_matrices.h"

/* Parametres de simulation */
#define NB_ECHANTILLONS 3000001U
#define PERIODE_US      10.0
#define FREQUENCE_MEC   100000U
#define TOLERANCE       0.1


/* Calcul de l'erreur relative en pourcentage */
static double erreur_relative(double valeur,
                              double reference)
{
    double erreur = valeur - reference;

    if (erreur < 0.0)
    {
        erreur = -erreur;
    }

    if (reference < 0.0)
    {
        reference = -reference;
    }

    return 100.0 * erreur / reference;
}


/* Conversion des ticks en microsecondes */
static double ticks_vers_us(XTime ticks)
{
    return (double)ticks * 1e6 /
           (double)COUNTS_PER_SECOND;
}


int main(void)
{
    /* Entrees du modele mecanique */
    double ia = 30.0;
    double TL = TL_INITIAL;

    /* Sorties physiques du modele */
    MechanicalOutputs sorties;

    /* Valeurs de reference MATLAB */
    const double wm_ref = 16.0013118163749;
    const double wl_ref = 16.0001252197755;
    const double theta_ref = 40.0004949319892;

    /* Reference de la force contre-electromotrice */
    const double e_ref = KE_MEC * wm_ref;

    /* Periode mecanique exprimee en ticks */
    const XTime periode_ticks =
        COUNTS_PER_SECOND / FREQUENCE_MEC;

    /* Variables de synchronisation */
    XTime activation_prevue;
    XTime activation_reelle;
    XTime activation_precedente = 0;

    /* Mesures du temps de calcul */
    XTime debut;
    XTime fin;
    XTime duree;

    XTime duree_totale = 0;
    XTime duree_max = 0;

    /* Mesures de la periode reelle */
    XTime periode_reelle;
    XTime periode_min = (XTime)-1;
    XTime periode_max = 0;
    XTime periode_totale = 0;

    /* Mesures du retard et de la gigue */
    XTime retard;
    XTime retard_max = 0;

    XTime gigue;
    XTime gigue_max = 0;

    /* Compteurs de depassements */
    uint32_t depassements_calcul = 0;
    uint32_t echeances_manquees = 0;

    /* Duree globale de l'experience */
    XTime debut_global;
    XTime fin_global;


    /* ========================================= */
    /* 1. INITIALISATION                         */
    /* ========================================= */

    init_platform();

    printf("\r\n");
    printf("====================================\r\n");
    printf("TEST MECANIQUE PERIODIQUE A53 + FCEM\r\n");
    printf("====================================\r\n");

    printf("Periode imposee : %.2f us\r\n",
           PERIODE_US);

    printf("Periode en ticks : %llu\r\n",
           (unsigned long long)periode_ticks);

    printf("Constante Ke : %.6f V.s/rad\r\n",
           (double)KE_MEC);

    /* Initialisation du modele mecanique */
    Mechanical_Init(ia, TL);

    /* Definition de la premiere activation */
    XTime_GetTime(&debut_global);

    activation_prevue =
        debut_global + periode_ticks;


    /* ========================================= */
    /* 2. BOUCLE PRINCIPALE PERIODIQUE           */
    /* ========================================= */

    for (uint32_t k = 0;
         k < NB_ECHANTILLONS;
         k++)
    {
        /* Variation du courant a 3 secondes */
        if (k < 300000U)
        {
            ia = 30.0;
        }
        else
        {
            ia = 40.0;
        }

        /* Variation du couple resistant a 6 secondes */
        if (k < 600000U)
        {
            TL = TL_INITIAL;
        }
        else
        {
            TL = 8.0;
        }

        /* Attendre la date d'activation prevue */
        do
        {
            XTime_GetTime(&activation_reelle);

        } while (activation_reelle <
                 activation_prevue);

        /* Debut de la mesure du calcul */
        XTime_GetTime(&debut);

        /*
         * Execution du modele mecanique.
         *
         * Les sorties calculees sont :
         * - Vitesse du rotor wm
         * - Vitesse de la charge wl
         * - Angle de torsion theta_s
         * - Force contre-electromotrice e
         */
        Mechanical_Step(ia, TL, &sorties);

        /* Fin de la mesure du calcul */
        XTime_GetTime(&fin);

        duree = fin - debut;


        /* Calcul du retard d'activation */
        retard = activation_reelle -
                 activation_prevue;

        if (retard > retard_max)
        {
            retard_max = retard;
        }


        /* Mesure de la periode reelle */
        if (k > 0U)
        {
            periode_reelle =
                activation_reelle -
                activation_precedente;

            periode_totale += periode_reelle;

            if (periode_reelle < periode_min)
            {
                periode_min = periode_reelle;
            }

            if (periode_reelle > periode_max)
            {
                periode_max = periode_reelle;
            }

            /* Ecart absolu par rapport a la periode */
            if (periode_reelle >= periode_ticks)
            {
                gigue = periode_reelle -
                        periode_ticks;
            }
            else
            {
                gigue = periode_ticks -
                        periode_reelle;
            }

            if (gigue > gigue_max)
            {
                gigue_max = gigue;
            }
        }

        /* Memorisation de l'activation actuelle */
        activation_precedente = activation_reelle;


        /* Accumulation des temps de calcul */
        duree_totale += duree;

        if (duree > duree_max)
        {
            duree_max = duree;
        }


        /* Verification du temps de calcul seul */
        if (duree > periode_ticks)
        {
            depassements_calcul++;
        }


        /* Verification de l'echeance du calcul */
        if (fin > activation_prevue + periode_ticks)
        {
            echeances_manquees++;
        }


        /* Date absolue de la prochaine activation */
        activation_prevue += periode_ticks;
    }


    /* Mesure de la duree globale */
    XTime_GetTime(&fin_global);


    /* ========================================= */
    /* 3. CALCUL DES ERREURS NUMERIQUES          */
    /* ========================================= */

    double erreur_wm =
        erreur_relative(sorties.wm, wm_ref);

    double erreur_wl =
        erreur_relative(sorties.wl, wl_ref);

    double erreur_theta =
        erreur_relative(sorties.theta_s,
                        theta_ref);

    /* Calcul de l'erreur relative de la FCEM */
    double erreur_e =
        erreur_relative(sorties.e, e_ref);


    /* ========================================= */
    /* 4. AFFICHAGE DES RESULTATS MECANIQUES     */
    /* ========================================= */

    printf("\r\n--- RESULTATS MECANIQUES ---\r\n");

    printf("Nombre d'echantillons : %lu\r\n",
           (unsigned long)NB_ECHANTILLONS);

    printf("Vitesse rotor : %.12f rad/s\r\n",
           sorties.wm);

    printf("Vitesse charge : %.12f rad/s\r\n",
           sorties.wl);

    printf("Angle de torsion : %.12f rad\r\n",
           sorties.theta_s);

    /* Affichage de la nouvelle sortie FCEM */
    printf("Force contre-electromotrice : %.12f V\r\n",
           sorties.e);


    /* ========================================= */
    /* 5. VALIDATION NUMERIQUE                   */
    /* ========================================= */

    printf("\r\n--- VALIDATION NUMERIQUE ---\r\n");

    printf("Erreur rotor : %.12e %%\r\n",
           erreur_wm);

    printf("Erreur charge : %.12e %%\r\n",
           erreur_wl);

    printf("Erreur torsion : %.12e %%\r\n",
           erreur_theta);

    /* Affichage de la reference de la FCEM */
    printf("Reference FCEM : %.12f V\r\n",
           e_ref);

    /* Affichage de l'erreur relative de la FCEM */
    printf("Erreur FCEM : %.12e %%\r\n",
           erreur_e);

    /* Validation individuelle de la FCEM */
    if (erreur_e < TOLERANCE)
    {
        printf("TEST FCEM REUSSI\r\n");
    }
    else
    {
        printf("TEST FCEM NON VALIDE\r\n");
    }

    /* Validation numerique des quatre sorties */
    if (erreur_wm < TOLERANCE &&
        erreur_wl < TOLERANCE &&
        erreur_theta < TOLERANCE &&
        erreur_e < TOLERANCE)
    {
        printf("TEST NUMERIQUE REUSSI\r\n");
    }
    else
    {
        printf("TEST NUMERIQUE NON VALIDE\r\n");
    }


    /* ========================================= */
    /* 6. MESURES DU TEMPS DE CALCUL             */
    /* ========================================= */

    printf("\r\n--- TEMPS DE CALCUL ---\r\n");

    printf("Temps moyen : %.6f us\r\n",
           ticks_vers_us(duree_totale) /
           NB_ECHANTILLONS);

    printf("Temps maximal observe : %.6f us\r\n",
           ticks_vers_us(duree_max));

    printf("Depassements du temps de calcul : %lu\r\n",
           (unsigned long)depassements_calcul);


    /* ========================================= */
    /* 7. MESURES DE SYNCHRONISATION             */
    /* ========================================= */

    printf("\r\n--- SYNCHRONISATION ---\r\n");

    printf("Periode theorique : %.6f us\r\n",
           PERIODE_US);

    printf("Periode moyenne : %.6f us\r\n",
           ticks_vers_us(periode_totale) /
           (NB_ECHANTILLONS - 1U));

    printf("Periode minimale : %.6f us\r\n",
           ticks_vers_us(periode_min));

    printf("Periode maximale : %.6f us\r\n",
           ticks_vers_us(periode_max));

    printf("Gigue maximale : %.6f us\r\n",
           ticks_vers_us(gigue_max));

    printf("Retard maximal : %.6f us\r\n",
           ticks_vers_us(retard_max));

    printf("Echeances manquees : %lu\r\n",
           (unsigned long)echeances_manquees);

    printf("Duree reelle du test : %.6f s\r\n",
           (double)(fin_global - debut_global) /
           (double)COUNTS_PER_SECOND);


    /* ========================================= */
    /* 8. BILAN TEMPOREL                         */
    /* ========================================= */

    printf("\r\n--- BILAN TEMPOREL ---\r\n");

    if (depassements_calcul == 0U &&
        echeances_manquees == 0U)
    {
        printf("AUCUNE ECHEANCE DE CALCUL MANQUEE\r\n");
    }
    else
    {
        printf("DEPASSEMENTS TEMPORELS DETECTES\r\n");
    }

    printf("\r\nFin du test periodique avec FCEM.\r\n");

    /* Liberation des ressources de la plateforme */
    cleanup_platform();

    return 0;
}
