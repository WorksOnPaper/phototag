/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * phototag: looks at the photos just taken, and writes what is in them beside
 * them (IMG_1234.XMP), for Lightroom and the like.
 *
 * The tags come from a trained model on the card, which looks at the CR2's
 * thumbnail. The CR2 is only read, and a sidecar that is there already is never
 * touched. The module waits for the camera to rest, and gives way at once to a
 * finger on the shutter button and to looking at photos.
 *
 *     phototag.c   the menu, the settings and the task
 *     tagscan.c    which photos, and when
 *     tagphoto.c   one photo: from the CR2 to the sidecar
 *     tagmodel.c   loads the model
 *     tagnet.c     runs it
 *     cr2pic.c     the thumbnail in a CR2, and its JPEG
 *     xmp.c        the text of a sidecar
 *     tagalias.c   English names, for a model in another language
 *     tagbox.c     messages on the screen
 *     taglog.c     the log
 */
/* size matters here, not speed */
#pragma GCC optimize("Os")

#include <module.h>
#include <dryos.h>
#include <config.h>
#include <fio-ml.h>
#include <menu.h>
#include <property.h>
#include <tasks.h>
#include "taglog.h"
#include "tagscan.h"

/* scripts/build.sh gives it: date.commit */
#ifndef PHOTOTAG_VERSION
#define PHOTOTAG_VERSION "unknown"
#endif

extern int ml_started;
extern int is_play_mode();

CONFIG_INT("phototag.on", tag_on, 1);
CONFIG_INT("phototag.show", show_tags, 1);

/* the whole card is to be done, or is being done */
static volatile int whole_card_asked = 0;

static void phototag_task()
{
    while (!ml_started)
    {
        msleep(200);
    }
    msleep(5000);
    taglog("phototag " PHOTOTAG_VERSION ", %s; new photos %s", camera_model,
           tag_on ? "on" : "off");
    tagscan_start();
    if (is_file(TAGSCAN_ALL_FILE))
    {
        whole_card_asked = 1;
    }
    TASK_LOOP
    {
        msleep(500);
        if (ml_shutdown_requested)
        {
            break;
        }
        /* to stop the whole card takes no memory, so that needn't wait */
        if (is_play_mode() && !(whole_card_asked && tagscan_stop))
        {
            tagscan_release();
            continue;
        }
        if (whole_card_asked)
        {
            if (tagscan_whole_card())
            {
                whole_card_asked = 0;
                tagscan_stop = 0;
            }
        }
        tagscan_new_photos();
    }
}

/*
 * On the 6D Mark II, ML's menu is open over Canon's playback, and there the
 * module has to keep its hands off the memory. So the menu is closed for the
 * work to begin, and opened meanwhile, it holds the work up.
 */
static MENU_SELECT_FUNC(whole_card_select)
{
    if (whole_card_asked)
    {
        tagscan_stop = 1;
    }
    else
    {
        tagscan_done = 0;
        whole_card_asked = 1;
        gui_stop_menu();
    }
}

static MENU_UPDATE_FUNC(whole_card_update)
{
    if (whole_card_asked && tagscan_stop)
    {
        MENU_SET_VALUE("Stopping");
    }
    else if (whole_card_asked && is_play_mode())
    {
        MENU_SET_VALUE("Paused, %d done", tagscan_done);
        MENU_SET_WARNING(MENU_WARN_INFO,
                         "Goes on when you leave the menu. SET stops it.");
    }
    else if (whole_card_asked)
    {
        MENU_SET_VALUE("%d done", tagscan_done);
        MENU_SET_WARNING(MENU_WARN_INFO,
                         "Working. SET stops it; what is done stays.");
    }
    else
    {
        MENU_SET_VALUE("Start");
    }
}

static MENU_UPDATE_FUNC(tag_on_update)
{
    if (tagscan_busy)
    {
        MENU_SET_WARNING(MENU_WARN_INFO, "Looking at photos now.");
    }
}

static struct menu_entry phototag_menu[] = {
    {
        .name = "Photo tags",
        .priv = &tag_on,
        .max = 1,
        .update = tag_on_update,
        .help = "Writes what is in each new CR2 beside it (.XMP).",
        .depends_on = DEP_PHOTO_MODE,
        .children =
            (struct menu_entry[]){
                {
                    .name = "Whole card",
                    .select = whole_card_select,
                    .update = whole_card_update,
                    .help = "Every CR2 on the card that has no .XMP yet.",
                },
                {
                    .name = "Show tags",
                    .priv = &show_tags,
                    .max = 1,
                    .help = "After a photo: its tags on the screen, "
                            "for some seconds.",
                    .help2 = "OFF: they only go into the .XMP.",
                },
                MENU_EOL,
            },
    },
};

static unsigned int phototag_init()
{
    taglog_init();
    menu_add("Shoot", phototag_menu, COUNT(phototag_menu));
    task_create("phototag", 0x1e, 0x2800, phototag_task, 0);
    return 0;
}

/*
 * ML calls this when the camera is switched off, and Canon waits for it. It
 * doesn't wait for our task, so the log can't be left to that.
 */
static unsigned int phototag_deinit()
{
    if (whole_card_asked)
    {
        taglog("switched off, the whole card is to be continued: %d done",
               tagscan_done);
    }
    taglog_close();
    return 0;
}

MODULE_INFO_START()
    MODULE_INIT(phototag_init)
    MODULE_DEINIT(phototag_deinit)
MODULE_INFO_END()

MODULE_CONFIGS_START()
    MODULE_CONFIG(tag_on)
    MODULE_CONFIG(show_tags)
MODULE_CONFIGS_END()
