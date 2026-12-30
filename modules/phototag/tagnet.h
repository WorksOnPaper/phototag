/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TAGNET_H
#define TAGNET_H
#include <stdint.h>

/* a model has no more tags than this */
#define TAGNET_MAX_TAGS 256

struct tagnet
{
    int size; /* the side of the picture it takes */
    int nops, ntags;
    const char *names; /* of the tags, a line each */
    const int32_t *ops;
    const uint8_t *data;
    int16_t *weights; /* 16 bits each, in the memory given */
    int16_t *input, *output;
    int16_t *saved;
};

/*
 * Is the file as model/convert.py wrote it? It has a checksum: on a card a file
 * can get damaged, and a model with a wrong number in it gives wrong tags.
 */
int tagnet_intact(const uint8_t *file, int bytes);

/*
 * How many bytes of memory tagnet_init() wants beside the file. 0: this isn't a
 * model that can be run. Everything the file asks for is checked here, so that
 * a damaged one is refused and can't make the camera read beyond its memory.
 */
int tagnet_mem(const uint8_t *file, int bytes);

/* the file and the memory have to stay. 0: not a model that we know */
int tagnet_init(struct tagnet *net, const uint8_t *file, int bytes, void *mem);

/*
 * Runs the model on a picture, size x size x 3 bytes.
 *
 * score  for each tag, its logit * 4096
 * on     for each tag, 1 if it passes its threshold
 * stop   may be 0. It is asked between the layers, some 70 times: when it
 *        returns 1, the rest isn't done and this returns 0
 */
int tagnet_run(struct tagnet *net, const uint8_t *rgb, int32_t *score,
               uint8_t *on, int (*stop)(void));

#endif
