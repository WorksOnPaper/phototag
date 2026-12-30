/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TAGMODEL_H
#define TAGMODEL_H

#include <stdint.h>
#include "tagnet.h"

/* the model: its weights, the tags' names and their thresholds */
#define TAGMODEL_FILE "ML/DATA/TAGMODEL.BIN"

#define TAGMODEL_MAX_TAGS TAGNET_MAX_TAGS

/* the tags' names. They are needed for longer than the model is loaded */
struct tagnames
{
    uint16_t start[TAGMODEL_MAX_TAGS];
    char text[5000];
    char alias[8000];
};

enum tagmodel_state
{
    TAGMODEL_READY,
    TAGMODEL_NO_MEMORY, /* just now: try again later */
    TAGMODEL_NONE       /* no file, or not one we can use */
};

extern struct tagnet tagmodel_net;

/* what is wrong with the model, for the screen; 0: nothing that is known */
const char *tagmodel_problem();

/*
 * The model is in the camera's picture memory, which Canon wants for playing
 * videos. So load it for a batch of photos only, and unload it at once.
 */
enum tagmodel_state tagmodel_load(struct tagnames *names);
void tagmodel_unload();

static inline const char *tagmodel_name(const struct tagnames *names, int tag)
{
    return names->text + names->start[tag];
}

#endif
