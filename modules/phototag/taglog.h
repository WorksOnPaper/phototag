/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TAGLOG_H
#define TAGLOG_H

/*
 * The log, ML/LOGS/PHOTOTAG.LOG. Lines are kept in memory, and go to the card
 * only when photos have been worked on (or there is no more room). So with
 * nothing to do, the card is left alone.
 */
/* before anything else here */
void taglog_init();

void taglog(const char *fmt, ...);
void taglog_flush();

/* writes what is left, for the last time */
void taglog_close();

#endif
