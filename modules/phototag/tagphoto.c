/* SPDX-License-Identifier: GPL-2.0-or-later */
/* size matters here, not speed */
#pragma GCC optimize("Os")

#include <dryos.h>
#include <fio-ml.h>
#include <mem.h>
#include <timer.h>
#include "cr2pic.h"
#include "tagalias.h"
#include "taglog.h"
#include "tagphoto.h"
#include "xmp.h"

/* a smaller file is no CR2, or one that isn't finished */
#define CR2_MIN_SIZE 1000000

/* where the pictures are is nearly always in this much of a CR2 */
#define CR2_HEAD_FIRST (48 << 10)

/* levels out of 255 between the lightest and the darkest part of a photo */
#define BLANK_LEVELS 6

#define THUMB_BYTES (320 * 240 * 3)

const char *photo_file_name(const struct photo *p)
{
    return p->path + strlen(p->path) - 12;
}

int photo_is_there(const struct photo *p)
{
    uint32_t size = 0;
    return !FIO_GetFileSize(p->path, &size) && size >= CR2_MIN_SIZE;
}

void photo_sidecar(char *out, const char *cr2)
{
    snprintf(out, PHOTO_PATH, "%s", cr2);
    int len = strlen(out);
    if (len > 4)
    {
        memcpy(out + len - 3, "XMP", 3);
    }
}

/* reads into ordinary (cached) memory, by way of io, which the card can use */
static int read_at(FILE *f, uint32_t at, uint8_t *to, int size, uint8_t *io,
                   int (*stop)())
{
    if (FIO_SeekSkipFile(f, at, SEEK_SET) != (int) at)
    {
        return 0;
    }
    while (size > 0)
    {
        int n = MIN(size, PHOTO_IO_SIZE);
        if (stop() || FIO_ReadFile(f, io, n) != n)
        {
            return 0;
        }
        memcpy(to, io, n);
        to += n;
        size -= n;
    }
    return 1;
}

/*
 * A lens cap, the dark, a blank wall: there is nothing to see, but the model
 * would see sunsets. Compares the brightness of 8 x 8 parts of the picture.
 */
static int is_blank(const uint8_t *rgb, int size)
{
    int part = size / 8;
    int darkest = 1 << 30;
    int lightest = 0;
    for (int i = 0; i < 64; i++)
    {
        int level = 0;
        for (int y = 0; y < part; y++)
        {
            for (int x = 0; x < part; x++)
            {
                int row = i / 8 * part + y;
                int column = i % 8 * part + x;
                const uint8_t *p = rgb + (row * size + column) * 3;
                level += p[0] + 2 * p[1] + p[2];
            }
        }
        darkest = MIN(darkest, level);
        lightest = MAX(lightest, level);
    }
    return lightest - darkest < BLANK_LEVELS * 4 * part * part;
}

static void take_surest(struct photo *p, const int32_t *score, uint8_t *on)
{
    while (p->ntags < PHOTO_MAX_TAGS)
    {
        int best = -1;
        for (int i = 0; i < tagmodel_net.ntags; i++)
        {
            if (on[i] && (best < 0 || score[i] > score[best]))
            {
                best = i;
            }
        }
        if (best < 0)
        {
            break;
        }
        on[best] = 0;
        p->tag[p->ntags++] = best;
    }
}

/* finds the thumbnail in the file and reads it into head */
static int read_thumbnail(FILE *f, uint32_t file_size, struct cr2pic *pic,
                          uint8_t *head, uint8_t *io, int (*stop)())
{
    int found = read_at(f, 0, head, CR2_HEAD_FIRST, io, stop)
                && cr2_find(pic, head, CR2_HEAD_FIRST, file_size);
    if (!found)
    {
        found = read_at(f, 0, head, CR2_HEAD, io, stop)
                && cr2_find(pic, head, CR2_HEAD, file_size);
    }
    return found && pic->thumb_bytes <= CR2_HEAD
           && read_at(f, pic->thumb_at, head, pic->thumb_bytes, io, stop);
}

/* since *start, which becomes now */
static int lap(int *start)
{
    int now = get_ms_clock();
    int took = now - *start;
    *start = now;
    return took;
}

enum photo_result photo_look(struct photo *p, uint8_t *io, int (*stop)())
{
    enum photo_result result = PHOTO_SKIPPED;
    int clock = get_ms_clock();
    uint32_t file_size = 0;
    if (FIO_GetFileSize(p->path, &file_size) || file_size < CR2_MIN_SIZE)
    {
        return PHOTO_SKIPPED;
    }
    FILE *f = FIO_OpenFile(p->path, O_RDONLY | O_SYNC);
    if (!f)
    {
        return PHOTO_SKIPPED;
    }

    /*
     * mem holds the thumbnail, the picture for the model, a score for each tag
     * and whether it is on. The picture is a whole number of words.
     */
    const int size = tagmodel_net.size;
    const int picture_bytes = size * size * 3;
    uint8_t *head = tmp_malloc(CR2_HEAD);
    uint8_t *mem =
        tmp_malloc(THUMB_BYTES + picture_bytes + TAGMODEL_MAX_TAGS * 5);
    void *work = tmp_malloc(JPG_WORK);
    if (!head || !mem || !work)
    {
        result = PHOTO_NO_MEMORY;
        goto out;
    }
    uint8_t *picture = mem + THUMB_BYTES;
    int32_t *score = (int32_t *) (picture + picture_bytes);
    uint8_t *on = (uint8_t *) (score + TAGMODEL_MAX_TAGS);

    struct cr2pic pic;
    if (!read_thumbnail(f, file_size, &pic, head, io, stop))
    {
        goto out;
    }
    p->ms[TIME_READ] = lap(&clock);

    int w, h;
    if (!jpg_small(head, pic.thumb_bytes, mem, &w, &h, work))
    {
        goto out;
    }
    thumb_square(&pic, mem, w, h, picture, size);
    p->blank = is_blank(picture, size);
    p->ms[TIME_PICTURE] = lap(&clock);

    if (!p->blank)
    {
        if (!tagnet_run(&tagmodel_net, picture, score, on, stop))
        {
            goto out;
        }
        take_surest(p, score, on);
    }
    p->ms[TIME_MODEL] = lap(&clock);
    result = PHOTO_DONE;

out:
    if (result == PHOTO_SKIPPED && stop())
    {
        result = PHOTO_INTERRUPTED;
    }
    if (mem)
    {
        tmp_free(mem);
    }
    if (work)
    {
        tmp_free(work);
    }
    if (head)
    {
        tmp_free(head);
    }
    FIO_CloseFile(f);
    return result;
}

static void log_photo(const struct photo *p, const struct tagnames *names)
{
    char tags[200] = "-";
    char name[12];
    const int *ms = p->ms;
    int len = 0;
    for (int i = 0; i < p->ntags && len < (int) sizeof(tags); i++)
    {
        const char *tag = tagalias_english(tagmodel_name(names, p->tag[i]));
        snprintf(tags + len, sizeof(tags) - len, "%s%s", i ? ", " : "", tag);
        len = strlen(tags);
    }
    /* "IMG_1234": ML's printf doesn't know "%.8s" */
    memcpy(name, photo_file_name(p), 8);
    name[8] = 0;
    taglog("%s %d ms = read %d + picture %d + model %d + write %d: %s", name,
           ms[TIME_READ] + ms[TIME_PICTURE] + ms[TIME_MODEL] + ms[TIME_WRITE],
           ms[TIME_READ], ms[TIME_PICTURE], ms[TIME_MODEL], ms[TIME_WRITE],
           p->blank ? "(blank)" : tags);
}

int photo_write(struct photo *p, const struct tagnames *names, char *buf,
                int size)
{
    char path[PHOTO_PATH];
    const char *tags[PHOTO_MAX_TAGS];
    int clock = get_ms_clock();
    photo_sidecar(path, p->path);
    if (is_file(path))
    {
        return 0;
    }
    for (int i = 0; i < p->ntags; i++)
    {
        tags[i] = tagmodel_name(names, p->tag[i]);
    }
    int len = xmp_make(buf, size, tags, p->ntags);
    FILE *f = len ? FIO_CreateFile(path) : 0;
    int ok = f && FIO_WriteFile(f, buf, len) == len;
    if (f)
    {
        FIO_CloseFile(f);
    }
    p->ms[TIME_WRITE] = lap(&clock);
    if (!ok)
    {
        if (f)
        {
            FIO_RemoveFile(path);
        }
        taglog("%s: can't be written", path);
        return 0;
    }
    log_photo(p, names);
    return 1;
}
