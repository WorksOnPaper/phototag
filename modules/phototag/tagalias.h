/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TAGALIAS_H
#define TAGALIAS_H

/*
 * For a model with tags in another language. The sidecars get the names as the
 * model has them, but ML's fonts are Latin only. This file on the card, if it
 * is there, gives English names for the screen and the log, a tag to a line:
 *
 *     Berge = mountains
 *
 * A tag that isn't in it is shown as it is.
 */
#define TAGALIAS_FILE "ML/DATA/TAGNAMES.TXT"

/* takes the file's n bytes at b. The names go to to, which has to stay */
void tagalias_read(const char *b, int n, char *to, int size);
void tagalias_forget();

const char *tagalias_english(const char *tag);

#endif
