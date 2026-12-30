/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TAGPHOTO_H
#define TAGPHOTO_H

#include <stdint.h>
#include "tagmodel.h"

#define PHOTO_PATH 48 /* "B:/DCIM/100CANON/IMG_1234.CR2" fits */
#define PHOTO_MAX_TAGS 12

/* the card's buffer that photo_look() wants, from fio_malloc */
#define PHOTO_IO_SIZE (256 << 10)

enum
{
    TIME_READ,
    TIME_PICTURE,
    TIME_MODEL,
    TIME_WRITE,
    TIMES
};

struct photo
{
    char path[PHOTO_PATH];
    int blank; /* nothing to see: a lens cap, the dark */
    int ntags;
    int16_t tag[PHOTO_MAX_TAGS]; /* the surest first */
    int ms[TIMES];               /* how long each step took */
};

enum photo_result
{
    PHOTO_DONE,
    PHOTO_SKIPPED,     /* not a photo for us */
    PHOTO_INTERRUPTED, /* try again later */
    PHOTO_NO_MEMORY    /* try again later */
};

/* the last 12 letters of a path: "IMG_1234.CR2" */
const char *photo_file_name(const struct photo *p);

/* is the file there, and big enough to be a finished CR2? */
int photo_is_there(const struct photo *p);

/* the path of the sidecar beside a CR2; out holds PHOTO_PATH */
void photo_sidecar(char *out, const char *cr2);

/*
 * Finds the photo's tags. The model has to be loaded. stop is asked often, and
 * the photo is PHOTO_INTERRUPTED when it returns 1.
 */
enum photo_result photo_look(struct photo *p, uint8_t *io, int (*stop)());

/*
 * Writes the sidecar, also when there are no tags, so that the photo isn't
 * looked at again. One that is there already is never touched. buf is for its
 * text. Returns 1 if it was written.
 */
int photo_write(struct photo *p, const struct tagnames *names, char *buf,
                int size);

#endif
