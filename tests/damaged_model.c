/*
 * Damaged model files. One with a wrong checksum is told apart. Without that
 * check, a file with a bit changed is either refused or runs without reading
 * or writing beyond its memory, which is as big as the module's and no bigger.
 *
 *     damaged_model TAGMODEL.BIN RUNS
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tagnet.h"

static uint8_t file[2000000];

/* 0: refused */
static int run(const uint8_t *model, int size)
{
    int need = tagnet_mem(model, size);
    if (!need)
    {
        return 0;
    }
    struct tagnet net;
    void *mem = malloc(need);
    if (!tagnet_init(&net, model, size, mem))
    {
        free(mem);
        return 0;
    }
    /* as in photo_look(): the picture, then the scores, then what is on */
    int picture_bytes = net.size * net.size * 3;
    uint8_t *picture = calloc(picture_bytes + TAGNET_MAX_TAGS * 5, 1);
    int32_t *score = (int32_t *) (picture + picture_bytes);
    uint8_t *on = (uint8_t *) (score + TAGNET_MAX_TAGS);
    tagnet_run(&net, picture, score, on, 0);
    for (const char *name = net.names; *name; name++)
    {
    }
    free(picture);
    free(mem);
    return 1;
}

/*
 * A file that fits together, but asks for more memory than there is: counted
 * in an int, the 4 GB come out as a few KB.
 */
static int huge_model()
{
    enum
    {
        CHANNELS = 4096,
        SIDE = 512,
        SHIFTS = 32 * CHANNELS,
        NAMES = SHIFTS + 4 * CHANNELS
    };

    static int32_t words[(32 + 3 * 48 + NAMES + 4) / 4];
    const int32_t header[8] = { 0x3147544D, SIDE, 3, 1, NAMES, 0, NAMES + 4 };
    const int32_t table[3][12] = {
        { 0, 3, CHANNELS, SIDE, SIDE, 1, 1, 0, 0, 0, SHIFTS },
        { 5, CHANNELS, CHANNELS, SIDE, 1, 0, 0, 1, 40 },
        { 6, CHANNELS, 1, 1, 1, 0, 0, 0, 0, 0, SHIFTS },
    };
    memcpy(words, header, sizeof(header));
    memcpy(words + 8, table, sizeof(table));
    for (int i = 0; i < CHANNELS; i++)
    {
        words[8 + 36 + SHIFTS / 4 + i] = 40;
    }
    return tagnet_mem((const uint8_t *) words, sizeof(words));
}

/* any numbers at all in the header and the table: only the checks are run */
static void wild_numbers(int size, int table, int runs)
{
    uint8_t *model = malloc(size);
    memcpy(model, file, size);
    for (int i = 0; i < runs; i++)
    {
        for (int k = 0; k < 1 + i % 3; k++)
        {
            int32_t *word = (int32_t *) model + 1 + rand() % (table / 4 - 1);
            *word = (int32_t) ((uint32_t) rand() * 2 >> rand() % 32);
        }
        tagnet_mem(model, size);
        memcpy(model, file, table);
    }
    free(model);
}

int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "rb");
    int size = fread(file, 1, sizeof(file), f);
    int runs = atoi(argv[2]);
    int table = 32 + 48 * *(int32_t *) (file + 8);
    if (huge_model())
    {
        printf("a model that needs 4 GB: %d bytes asked for\n", huge_model());
        return 1;
    }
    wild_numbers(size, table, runs * 50);
#ifdef ONLY_CHECKS
    return 0;
#endif
    int refused = 0;
    int ran = 0;
    uint8_t *model = malloc(size);
    srand(1);

    memcpy(model, file, size);
    if (!tagnet_intact(model, size) || !run(model, size))
    {
        puts("the model as it is: refused");
        return 1;
    }
    for (int i = 0; i < runs; i++)
    {
        /* the header and the table are few bytes, but every one counts */
        int at = rand() % (i % 8 ? table : size);
        memcpy(model, file, size);
        model[at] ^= 1 << rand() % 8;
        if (tagnet_intact(model, size))
        {
            printf("bit changed at %d: the checksum doesn't see it\n", at);
            return 1;
        }
        if (run(model, size))
        {
            ran++;
        }
        else
        {
            refused++;
        }
    }
    free(model);
    for (int i = 0; i < 20; i++)
    {
        /* cut short */
        int left = size - 1 - rand() % 5000;
        model = malloc(left);
        memcpy(model, file, left);
        if (tagnet_intact(model, left) || run(model, left))
        {
            printf("%d bytes of %d: taken for a model\n", left, size);
            return 1;
        }
        free(model);
    }
    printf("%d damaged models: %d refused, %d ran\n", runs, refused, ran);
    return !(refused && ran);
}
