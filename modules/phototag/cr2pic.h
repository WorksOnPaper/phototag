/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef CR2PIC_H
#define CR2PIC_H
#include <stdint.h>

struct cr2pic
{
    int w, h;                  /* of the photo itself */
    int orientation;           /* as in EXIF: 1, 3, 6 or 8 */
    int jpeg_at, jpeg_bytes;   /* the big JPEG in the file */
    int thumb_at, thumb_bytes; /* the thumbnail, a JPEG too */
};

/* what cr2_find() needs of a file, at most */
#define CR2_HEAD (128 << 10)

/*
 * Finds the JPEGs in a CR2, from its first bytes: CR2_HEAD of them, or fewer.
 * 0: it isn't a CR2, or that wasn't enough.
 */
int cr2_find(struct cr2pic *pic, const uint8_t *data, int bytes,
             uint32_t file_size);

/* bytes of memory for jpg_small(), on a word */
#define JPG_WORK 24576

/*
 * Decodes a small baseline JPEG, up to 320 x 240, and sets w and h. rgb holds
 * 320 * 240 * 3 bytes. 0: can't be decoded.
 */
int jpg_small(const uint8_t *data, int bytes, uint8_t *rgb, int *w, int *h,
              void *work);

/*
 * Makes the picture for the model, size x size: the thumbnail without Canon's
 * black bars, and upright.
 */
void thumb_square(const struct cr2pic *pic, const uint8_t *rgb, int w, int h,
                  uint8_t *out, int size);

#endif
