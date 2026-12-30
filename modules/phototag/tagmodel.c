/* SPDX-License-Identifier: GPL-2.0-or-later */
/* size matters here, not speed */
#pragma GCC optimize("Os")

#include <dryos.h>
#include <fio-ml.h>
#include <mem.h>
#include <timer.h>
#include "tagalias.h"
#include "taglog.h"
#include "tagmodel.h"

struct tagnet tagmodel_net;

static uint8_t *model = 0;     /* the file */
static uint8_t *model_mem = 0; /* what tagnet needs beside it */

/* the file is no model for us: no use in reading it again */
static int unusable = 0;

const char *tagmodel_problem()
{
    if (!is_file(TAGMODEL_FILE))
    {
        return "no " TAGMODEL_FILE;
    }
    return unusable ? "TAGMODEL.BIN can't be used" : 0;
}

void tagmodel_unload()
{
    if (model_mem)
    {
        tmp_free(model_mem);
    }
    if (model)
    {
        tmp_free(model);
    }
    model = model_mem = 0;
}

/* the model has a name to a line */
static void read_names(struct tagnames *names)
{
    char *text = names->text;
    int at = 0;
    memcpy(text, tagmodel_net.names, strlen(tagmodel_net.names) + 1);
    for (int i = 0; i < tagmodel_net.ntags; i++)
    {
        names->start[i] = at;
        while (text[at] && text[at] != '\n')
        {
            at++;
        }
        if (text[at])
        {
            text[at++] = 0;
        }
    }

    int size = 0;
    uint8_t *alias = 0;
    if (is_file(TAGALIAS_FILE))
    {
        alias = read_entire_file(TAGALIAS_FILE, &size);
    }
    tagalias_read((char *) alias, alias ? size : 0, names->alias,
                  sizeof(names->alias));
    if (alias)
    {
        fio_free(alias);
    }
}

enum tagmodel_state tagmodel_load(struct tagnames *names)
{
    static int loaded_before = 0;
    int start = get_ms_clock();
    if (unusable)
    {
        return TAGMODEL_NONE;
    }
    if (!is_file(TAGMODEL_FILE))
    {
        unusable = 1;
        taglog("no " TAGMODEL_FILE " on the card: nothing to do");
        return TAGMODEL_NONE;
    }

    int size = 0;
    uint8_t *file = read_entire_file(TAGMODEL_FILE, &size);
    if (!file)
    {
        return TAGMODEL_NO_MEMORY;
    }
    int ok = 0;
    int mem_size = tagnet_mem(file, size);
    if (mem_size)
    {
        model = tmp_malloc(size);
        model_mem = model ? tmp_malloc(mem_size) : 0;
        if (!model_mem)
        {
            fio_free(file);
            tagmodel_unload();
            return TAGMODEL_NO_MEMORY;
        }
        memcpy(model, file, size);
        /* the copy is in ordinary memory, which is quick to read */
        ok = tagnet_intact(model, size)
             && tagnet_init(&tagmodel_net, model, size, model_mem)
             && strlen(tagmodel_net.names) < sizeof(names->text);
    }
    fio_free(file);
    if (!ok)
    {
        unusable = 1;
        taglog("model: can't be used. Damaged, or made for an older phototag");
        tagmodel_unload();
        return TAGMODEL_NONE;
    }

    read_names(names);
    int took = get_ms_clock() - start;
    if (loaded_before)
    {
        taglog("model: loaded again, %d ms", took);
    }
    else
    {
        taglog("model: %d tags, loaded in %d ms", tagmodel_net.ntags, took);
    }
    loaded_before = 1;
    return TAGMODEL_READY;
}
