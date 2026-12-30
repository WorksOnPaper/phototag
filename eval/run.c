#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tagnet.h"
#include "cr2pic.h"

/* run MODEL OUT LIST: a line "orient path"; path .jpg (thumbnail) or .raw (size
 * x size x 3) */
int main(int c, char **v)
{
    static uint8_t f[4000000];
    FILE *a = fopen(v[1], "rb");
    int n = fread(f, 1, sizeof f, a);
    struct tagnet t;
    if (!tagnet_init(&t, f, n, malloc(tagnet_mem(f, n))))
    {
        return 1;
    }
    FILE *l = fopen(v[3], "r"), *o = fopen(v[2], "wb");
    int or ;
    char p[300];
    static uint8_t b[200000], rgb[320 * 240 * 3], in[224 * 224 * 3];
    static uint32_t w[JPG_WORK / 4];
    int32_t z[256];
    uint8_t on[256];
    while (fscanf(l, "%d %299s", & or, p) == 2)
    {
        a = fopen(p, "rb");
        if (p[strlen(p) - 1] == 'w')
        {
            if (fread(in, 1, t.size * t.size * 3, a) < 1)
            {
                return 2;
            }
        }
        else
        {
            int n = fread(b, 1, sizeof b, a), W, H;
            if (!jpg_small(b, n, rgb, &W, &H, w))
            {
                puts(p);
                return 3;
            }
            struct cr2pic q = { 6240, 4160, or };
            thumb_square(&q, rgb, W, H, in, t.size);
        }
        fclose(a);
        tagnet_run(&t, in, z, on, 0);
        fwrite(z, 4, t.ntags, o);
    }
}
