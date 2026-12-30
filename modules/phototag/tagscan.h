/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TAGSCAN_H
#define TAGSCAN_H

/* Which photos to work on, and when. All of it runs in phototag's task. */

/*
 * An empty file that asks for the whole card at the start of the camera. The
 * menu makes it too. It stays until the card is done: switched off half-way,
 * the camera goes on the next time.
 */
#define TAGSCAN_ALL_FILE "ML/DATA/TAGALL"

/* the settings, from the menu */
extern int tag_on;
extern int show_tags;

/* for the menu, which runs in another task */
extern volatile int tagscan_busy; /* photos are looked at now */
extern volatile int tagscan_stop; /* set it to stop the whole card */
extern int tagscan_done;          /* photos, since the whole card began */

/* the photos taken from now on are new, and the last few before are checked */
void tagscan_start();

/* does the new photos when it is time; call it twice a second */
void tagscan_new_photos();

/* every photo without a sidecar. 0: no memory for the list, try again */
int tagscan_whole_card();

/* gives the memory back, for Canon to play photos and videos */
void tagscan_release();

#endif
