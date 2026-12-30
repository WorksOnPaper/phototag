/* SPDX-License-Identifier: GPL-2.0-or-later */
/* size matters here, not speed */
#pragma GCC optimize("Os")

#include <dryos.h>
#include <bmp.h>
#include <lens.h>
#include <mem.h>
#include <notify_box.h>
#include "tagbox.h"

/*
 * On DIGIC 7, ML and Canon draw on one layer. NotifyBox goes away by clearing
 * all of it, but Canon doesn't paint its screen again, and it stays black. So
 * there we draw the message ourselves, keep what was under it, and put that
 * back.
 *
 * Other cameras have no rgb_vram_info. The loader then takes the stand-in from
 * here, which is 0, and NotifyBox does the job.
 */
static uint32_t *no_layer = 0;
extern uint32_t *rgb_vram_info __attribute__((weak, alias("no_layer")));

/* struct MARV: signature, pixels, opacity, flags, width, height */
#ifndef LAYER_PIXELS
#define LAYER_PIXELS(info) (info)[1]
#endif
#define LAYER_WIDTH(info) (info)[4]
#define LAYER_HEIGHT(info) (info)[5]

/* the layer: ARGB, a word to a pixel. ML's 720 x 480 begin at 120, 30 */
#define LAYER_PITCH 960
#define LAYER_X0 120
#define LAYER_Y0 30

#define BOX_FONT FONT_MED_LARGE
#define BOX_LINE_HEIGHT 31
#define BOX_X 40
#define BOX_Y 44
#define BOX_MAX_WIDTH 640
#define BOX_PAD_X 12
#define BOX_PAD_Y 7

/* what fits: in our box, and in NotifyBox, which takes 99 letters */
#define BOX_TEXT_WIDTH 610
#define BOX_LINES 4
#define NOTIFY_TEXT_WIDTH 600
#define NOTIFY_LINES 3
#define NOTIFY_LETTERS 98

/* copies the line at text, and returns where the next one begins */
static const char *next_line(const char *text, char *line, int size)
{
    int len = 0;
    while (*text && *text != '\n')
    {
        if (len < size - 1)
        {
            line[len++] = *text;
        }
        text++;
    }
    line[len] = 0;
    return *text ? text + 1 : text;
}

/* has another screen been painted over the box? */
static int painted_over(const uint32_t *layer, const uint32_t *box, int w,
                        int h)
{
    int different = 0;
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            different += layer[y * LAYER_PITCH + x] != box[y * w + x];
        }
    }
    return different > w * h / 16;
}

static void copy_from_layer(uint32_t *to, const uint32_t *layer, int w, int h)
{
    for (int y = 0; y < h; y++)
    {
        memcpy(to + y * w, layer + y * LAYER_PITCH, w * 4);
    }
}

/* shows text (lines end with \n) in a black box; 0: can't be done here */
static int show_box(const char *text, int (*stop)())
{
    uint32_t *info = rgb_vram_info;
    uint32_t *layer = info ? (uint32_t *) LAYER_PIXELS(info) : 0;
    if (lv || !layer || LAYER_WIDTH(info) != LAYER_PITCH
        || LAYER_HEIGHT(info) < 540)
    {
        return 0;
    }

    char line[100];
    int lines = 0;
    int w = 0;
    for (const char *p = text; *p; lines++)
    {
        p = next_line(p, line, sizeof(line));
        w = MAX(w, bmp_string_width(BOX_FONT, line));
    }
    w = MIN(w + 2 * BOX_PAD_X, BOX_MAX_WIDTH);
    int h = lines * BOX_LINE_HEIGHT + 2 * BOX_PAD_Y;

    /* what was there before, and what it looks like with the box */
    uint32_t *before = tmp_malloc(w * h * 4 * 2);
    if (!before)
    {
        return 0;
    }
    uint32_t *with_box = before + w * h;
    layer += (LAYER_Y0 + BOX_Y) * LAYER_PITCH + LAYER_X0 + BOX_X;
    copy_from_layer(before, layer, w, h);

    bmp_fill(COLOR_BLACK, BOX_X, BOX_Y, w, h);
    int y = BOX_Y + BOX_PAD_Y;
    for (const char *p = text; *p; y += BOX_LINE_HEIGHT)
    {
        p = next_line(p, line, sizeof(line));
        bmp_printf(FONT(BOX_FONT, COLOR_WHITE, COLOR_BLACK), BOX_X + BOX_PAD_X,
                   y, "%s", line);
    }
    /* ML puts it on the layer within 50 ms */
    msleep(200);
    copy_from_layer(with_box, layer, w, h);

    int other = 0;
    for (int t = 0; t < 60 + lines * 20 && !other && !stop(); t++)
    {
        msleep(50);
        other = painted_over(layer, with_box, w, h);
    }

    /*
     * Clear ML's own buffer by hand. bmp_fill would have the screen shown
     * anew, and with Canon half-way through painting its menu that was a flash
     * of magenta.
     */
    uint8_t *ml = bmp_vram();
    for (int i = 0; ml && i < h; i++)
    {
        memset(ml + (BOX_Y + i) * LAYER_PITCH + BOX_X, COLOR_EMPTY, w);
    }
    if (!other)
    {
        /* let a refresh that had begun finish */
        msleep(100);
    }
    if (!other && rgb_vram_info == info && !painted_over(layer, with_box, w, h))
    {
        for (int i = 0; i < h; i++)
        {
            for (int x = 0; x < w; x++)
            {
                /* Canon may have changed some of it meanwhile */
                if (layer[i * LAYER_PITCH + x] == with_box[i * w + x])
                {
                    layer[i * LAYER_PITCH + x] = before[i * w + x];
                }
            }
        }
        /* this shows it */
        bmp_fill(COLOR_EMPTY, BOX_X, BOX_Y, w, h);
    }
    tmp_free(before);
    return 1;
}

void tagbox_message(int (*stop)(), const char *fmt, ...)
{
    char text[90];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    if (!show_box(text, stop))
    {
        NotifyBox(4000, "%s", text);
    }
}

/*
 * "1234: sky, clouds, street" in lines no wider than width. What finds no room
 * is counted: "+3".
 */
static void tags_to_lines(char *to, int size, int font, int width,
                          int max_lines, const char *number,
                          const char *const *tags, int ntags)
{
    int lines = 1;
    int line_start = 0;
    int len = snprintf(to, size, "%s", number);
    for (int i = 0; i < ntags; i++)
    {
        int left = ntags - i;
        /* room for the separator, and for "+NN" after it */
        if (len + (int) strlen(tags[i]) + 10 > size)
        {
            snprintf(to + len, size - len, " +%d", left);
            return;
        }
        snprintf(to + len, size - len, "%s%s", i ? ", " : ": ", tags[i]);
        int reserve = lines == max_lines && left > 1 ? 50 : 0;
        if (bmp_string_width(font, to + line_start) + reserve > width)
        {
            to[len] = 0;
            if (lines == max_lines)
            {
                snprintf(to + len, size - len, " +%d", left);
                return;
            }
            snprintf(to + len, size - len, "%s\n%s", i ? "," : ":", tags[i]);
            lines++;
            line_start = len + 2;
        }
        len += strlen(to + len);
    }
}

void tagbox_tags(int (*stop)(), const char *number, const char *const *tags,
                 int ntags)
{
    char text[260];
    tags_to_lines(text, sizeof(text), BOX_FONT, BOX_TEXT_WIDTH, BOX_LINES,
                  number, tags, ntags);
    if (show_box(text, stop))
    {
        return;
    }
    tags_to_lines(text, NOTIFY_LETTERS, FONT_LARGE, NOTIFY_TEXT_WIDTH,
                  NOTIFY_LINES, number, tags, ntags);
    NotifyBox(5000, "%s", text);
}
