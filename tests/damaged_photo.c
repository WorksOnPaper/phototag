/*
 * Damaged CR2 files and thumbnails through the decoder. Every buffer is as big
 * as the module's and no bigger, so the address checks see each step beyond.
 *
 *     damaged_photo PHOTO.CR2 RUNS
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cr2pic.h"

#define MIN_OF(a, b) ((a) < (b) ? (a) : (b))

static uint8_t file[1300000];

/* changes a few bytes among the first range of them */
static void damage(uint8_t *bytes, int range, int times)
{
    for (int i = 0; i < times; i++)
    {
        int at = rand() % range;
        bytes[at] = rand() % 4 ? rand() : bytes[at] ^ (1 << rand() % 8);
    }
}

int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "rb");
    int size = fread(file, 1, sizeof(file), f);
    int runs = atoi(argv[2]);
    int found = 0;
    int decoded = 0;
    srand(1);
    for (int run = 0; run < runs; run++)
    {
        int head_size = rand() % 3 ? 48 << 10 : CR2_HEAD;
        uint8_t *head = malloc(head_size);
        memcpy(head, file, head_size);
        /* the directories are in the first bytes */
        damage(head, rand() % 3 ? 80 : 6000, 1 + rand() % 6);

        struct cr2pic pic;
        uint32_t file_size = rand() % 4 ? size : rand() % size;
        if (cr2_find(&pic, head, head_size, file_size)
            && pic.thumb_bytes <= CR2_HEAD)
        {
            found++;
            int thumb_size =
                rand() % 5 ? pic.thumb_bytes : rand() % pic.thumb_bytes + 1;
            uint8_t *thumb = malloc(thumb_size);
            memcpy(thumb, file + pic.thumb_at, thumb_size);
            /* and the tables of a JPEG */
            damage(thumb, rand() % 2 ? MIN_OF(700, thumb_size) : thumb_size,
                   rand() % 8);

            uint8_t *rgb = malloc(320 * 240 * 3);
            uint8_t *picture = malloc(160 * 160 * 3);
            void *work = malloc(JPG_WORK);
            int w, h;
            if (jpg_small(thumb, thumb_size, rgb, &w, &h, work))
            {
                decoded++;
                thumb_square(&pic, rgb, w, h, picture, 160);
            }
            free(thumb);
            free(rgb);
            free(picture);
            free(work);
        }
        free(head);
    }
    printf("%d damaged photos: %d found, %d decoded\n", runs, found, decoded);
    return !(found && decoded);
}
