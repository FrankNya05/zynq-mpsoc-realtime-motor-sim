/**
 * @file  comm_serie.h
 * @brief Liaison carte <-> PC par le port serie USB (COM3, 115200 bauds).
 *        Plan B en attendant l'Ethernet : memes donnees que l'UDP (docs/interfaces.md).
 */
#ifndef COMM_SERIE_H
#define COMM_SERIE_H

/* Cree les deux taches (envoi des donnees, reception des consignes). A appeler une seule fois. */
void comm_serie_demarrer(void);

#endif
