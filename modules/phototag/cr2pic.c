/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The thumbnail inside a CR2, 160 x 120, as a picture: where it is in the file,
 * a decoder for its JPEG, and what the model wants to see of it.
 *
 * All of it comes from a file that may be damaged. So every offset and length
 * is checked before it is used.
 */
#include <string.h>
#include "cr2pic.h"

/*
 * A CR2 is a TIFF: directories (IFDs) with entries of 12 bytes, which are the
 * tag, the type, the count and the value. The first directory has the big JPEG,
 * the second one the thumbnail.
 */
enum
{
    TAG_WIDTH = 0x100,
    TAG_HEIGHT = 0x101,
    TAG_STRIP_AT = 0x111,
    TAG_ORIENTATION = 0x112,
    TAG_STRIP_BYTES = 0x117,
    TAG_JPEG_AT = 0x201,
    TAG_JPEG_BYTES = 0x202
};

#define TYPE_SHORT 3
#define MAX_ENTRIES 200
#define MAX_JPEG (24u << 20)

/* a number of 2 or 4 bytes, the lowest first. 0 if it is beyond the end */
static uint32_t read_le(const uint8_t *data, int bytes, uint32_t at, int size)
{
    if (at > (uint32_t) bytes || (uint32_t) bytes - at < (uint32_t) size)
    {
        return 0;
    }
    return size == 2 ? (uint32_t) (data[at] | data[at + 1] << 8)
                     : data[at] | data[at + 1] << 8 | data[at + 2] << 16
                           | (uint32_t) data[at + 3] << 24;
}

int cr2_find(struct cr2pic *pic, const uint8_t *data, int bytes,
             uint32_t file_size)
{
    memset(pic, 0, sizeof(*pic));
    if (bytes < 16 || memcmp(data, "II*\0", 4) || data[8] != 'C'
        || data[9] != 'R')
    {
        return 0;
    }
    uint32_t at = read_le(data, bytes, 4, 4);
    for (int ifd = 0; ifd < 2 && at; ifd++)
    {
        int nentries = read_le(data, bytes, at, 2);
        uint32_t jpeg_at = 0, jpeg_bytes = 0;
        if (!nentries || nentries > MAX_ENTRIES)
        {
            return 0;
        }
        for (int i = 0; i < nentries; i++)
        {
            uint32_t entry = at + 2 + 12 * i,
                     tag = read_le(data, bytes, entry, 2),
                     value = read_le(
                         data, bytes, entry + 8,
                         read_le(data, bytes, entry + 2, 2) == TYPE_SHORT ? 2
                                                                          : 4);
            if (ifd == 0 && tag == TAG_WIDTH)
            {
                pic->w = value & 0xFFFF;
            }
            if (ifd == 0 && tag == TAG_HEIGHT)
            {
                pic->h = value & 0xFFFF;
            }
            if (ifd == 0 && tag == TAG_ORIENTATION)
            {
                pic->orientation = value;
            }
            if (tag == (ifd ? TAG_JPEG_AT : TAG_STRIP_AT))
            {
                jpeg_at = value;
            }
            if (tag == (ifd ? TAG_JPEG_BYTES : TAG_STRIP_BYTES))
            {
                jpeg_bytes = value;
            }
        }
        if (jpeg_bytes < 200 || jpeg_bytes > MAX_JPEG || jpeg_at > file_size
            || file_size - jpeg_at < jpeg_bytes)
        {
            return 0;
        }
        if (ifd)
        {
            pic->thumb_at = jpeg_at;
            pic->thumb_bytes = jpeg_bytes;
        }
        else
        {
            pic->jpeg_at = jpeg_at;
            pic->jpeg_bytes = jpeg_bytes;
        }
        at = read_le(data, bytes, at + 2 + 12 * nentries, 4);
    }
    return pic->thumb_bytes && pic->jpeg_bytes && pic->w > 0 && pic->h > 0;
}

/*
 * A decoder for baseline JPEG: three components, 8 bits, Huffman codes. It
 * takes 4:4:4, 4:2:2 and 4:2:0, and restart markers.
 */
enum
{
    M_SOF0 = 0xC0, /* the size of the picture, baseline */
    M_SOF1 = 0xC1, /* other kinds of JPEG, which we don't know */
    M_SOF2 = 0xC2,
    M_SOF3 = 0xC3,
    M_DHT = 0xC4, /* Huffman tables */
    M_RST0 = 0xD0,
    M_RST7 = 0xD7,
    M_SOS = 0xDA, /* the data begins */
    M_DQT = 0xDB, /* quantisation tables */
    M_DRI = 0xDD  /* how often there is a restart marker */
};

#define FAST_BITS 9

/*
 * A Huffman table. Codes of up to FAST_BITS are looked up at once. For the
 * others: a code of l bits is one if it is below max[l], seen as 16 bits, and
 * off[l] added to it says which value it stands for.
 */
struct huff
{
    uint16_t fast[1 << FAST_BITS]; /* length << 8 | value; 0: longer */
    int32_t max[18];
    int32_t off[17];
    uint8_t val[256];
    int ok;
};

struct jpg
{
    /* the data, and the bits that were taken from it: the next one is on top */
    const uint8_t *p, *end;
    uint32_t bits;
    int nbits;
    int dead; /* bytes missing at the end, about */

    /* the picture, and for each component its sampling and its tables */
    int w, h, ncomps;
    int h_samples[3], v_samples[3];
    int quant[3], dc_table[3], ac_table[3];
    int restart_every; /* blocks between restart markers */

    uint16_t quant_tables[4][64];
    struct huff dc[2], ac[2];
};

typedef char
    work_is_big_enough[sizeof(struct jpg) + 64 * 4 <= JPG_WORK ? 1 : -1];

/* the order of the 64 values of a block in the file */
/* clang-format off */
static const uint8_t zigzag[64] = {
    0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,
    12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6,  7,  14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63,
};
/* clang-format on */

/* count has the number of codes of 1 to 16 bits. 0: the table makes no sense */
static int huff_make(struct huff *huff, const uint8_t *count,
                     const uint8_t *values, int nvalues)
{
    int code = 0, k = 0;
    memset(huff, 0, sizeof(*huff));
    memcpy(huff->val, values, nvalues);
    for (int length = 1; length <= 16; length++)
    {
        huff->off[length] = k - code;
        for (int i = 0; i < count[length - 1]; i++, code++, k++)
        {
            if (length <= FAST_BITS)
            {
                for (int j = 0, n = 1 << (FAST_BITS - length); j < n; j++)
                {
                    int index = (code << (FAST_BITS - length)) + j;
                    if (index >= 1 << FAST_BITS)
                    {
                        return 0;
                    }
                    huff->fast[index] = length << 8 | values[k];
                }
            }
        }
        if (code > 1 << length)
        {
            return 0;
        }
        /* codes of this length are below it, at 16 bits */
        huff->max[length] = count[length - 1] ? code << (16 - length) : -1;
        code <<= 1;
    }
    huff->ok = 1;
    return 1;
}

/* gets 25 bits or more. After the end of the data they are zeros */
static void fill_bits(struct jpg *j)
{
    while (j->nbits <= 24)
    {
        int byte = 0;
        if (j->p < j->end)
        {
            byte = *j->p;
            if (byte != 0xFF)
            {
                j->p++;
            }
            else if (j->p + 1 < j->end && !j->p[1])
            {
                j->p += 2;
            }
            /* a marker: zeros from here */
            else
            {
                byte = 0;
                j->dead++;
            }
        }
        else
        {
            j->dead++;
        }
        j->bits |= (uint32_t) byte << (24 - j->nbits);
        j->nbits += 8;
    }
}

/* the value that the next Huffman code stands for */
static inline int next_symbol(struct jpg *j, const struct huff *huff)
{
    if (j->nbits < 16)
    {
        fill_bits(j);
    }
    int found = huff->fast[j->bits >> (32 - FAST_BITS)];
    if (found)
    {
        j->bits <<= found >> 8;
        j->nbits -= found >> 8;
        return found & 0xFF;
    }
    int32_t code = j->bits >> 16;
    for (int length = FAST_BITS + 1; length <= 16; length++)
    {
        if (code < huff->max[length])
        {
            int index = (code >> (16 - length)) + huff->off[length];
            j->bits <<= length;
            j->nbits -= length;
            return huff->val[index & 0xFF];
        }
    }
    j->dead += 1000;
    return 0;
}

/* a number of n bits, as JPEG writes it: the lower half are negative ones */
static inline int next_value(struct jpg *j, int n)
{
    if (!n)
    {
        return 0;
    }
    if (j->nbits < n)
    {
        fill_bits(j);
    }
    int value = j->bits >> (32 - n);
    j->bits <<= n;
    j->nbits -= n;
    return value < 1 << (n - 1) ? value - (1 << n) + 1 : value;
}

/* everything up to the data. 0: not a JPEG that we can read */
static int read_headers(struct jpg *j, const uint8_t *data, int bytes)
{
    memset(j, 0, sizeof(*j));
    if (bytes < 4 || data[0] != 0xFF || data[1] != 0xD8)
    {
        return 0;
    }
    for (int at = 2; at + 4 <= bytes;)
    {
        if (data[at] != 0xFF)
        {
            return 0;
        }
        int marker = data[at + 1], len = data[at + 2] << 8 | data[at + 3];
        if (marker == 0xFF)
        {
            at++;
            continue;
        }
        const uint8_t *p = data + at + 4, *end = data + at + 2 + len;
        if (len < 2 || at + 2 + len > bytes)
        {
            return 0;
        }
        if (marker == M_DQT)
        {
            while (p < end)
            {
                int table = *p & 15, wide = *p >> 4;
                if (table > 3 || wide > 1 || end - p < 1 + 64 * (wide + 1))
                {
                    return 0;
                }
                p++;
                for (int i = 0; i < 64; i++, p += wide + 1)
                {
                    j->quant_tables[table][i] = wide ? p[0] << 8 | p[1] : p[0];
                }
            }
        }
        else if (marker == M_DHT)
        {
            while (p < end)
            {
                int id = p[0], total = 0;
                if ((id & 15) > 1 || id >> 4 > 1 || end - p < 17)
                {
                    return 0;
                }
                for (int i = 1; i <= 16; i++)
                {
                    total += p[i];
                }
                if (total > 256 || end - p < 17 + total
                    || !huff_make(id >> 4 ? &j->ac[id & 15] : &j->dc[id & 15],
                                  p + 1, p + 17, total))
                {
                    return 0;
                }
                p += 17 + total;
            }
        }
        else if (marker == M_SOF0)
        {
            if (len < 17 || p[0] != 8 || p[5] != 3)
            {
                return 0;
            }
            j->h = p[1] << 8 | p[2];
            j->w = p[3] << 8 | p[4];
            j->ncomps = 3;
            for (int i = 0; i < 3; i++)
            {
                j->h_samples[i] = p[7 + 3 * i] >> 4;
                j->v_samples[i] = p[7 + 3 * i] & 15;
                j->quant[i] = p[8 + 3 * i];
                if (j->quant[i] > 3 || j->h_samples[i] < 1
                    || j->h_samples[i] > 2 || j->v_samples[i] < 1
                    || j->v_samples[i] > 2)
                {
                    return 0;
                }
            }
            if (j->h_samples[1] != 1 || j->v_samples[1] != 1
                || j->h_samples[2] != 1 || j->v_samples[2] != 1 || !j->w
                || !j->h)
            {
                return 0;
            }
        }
        else if (marker == M_SOF1 || marker == M_SOF2 || marker == M_SOF3)
        {
            return 0;
        }
        else if (marker == M_DRI && len >= 4)
        {
            j->restart_every = p[0] << 8 | p[1];
        }
        else if (marker == M_SOS)
        {
            if (!j->ncomps || len < 12 || p[0] != 3)
            {
                return 0;
            }
            for (int i = 0; i < 3; i++)
            {
                j->dc_table[i] = p[2 + 2 * i] >> 4;
                j->ac_table[i] = p[2 + 2 * i] & 15;
                if (j->dc_table[i] > 1 || j->ac_table[i] > 1
                    || !j->dc[j->dc_table[i]].ok || !j->ac[j->ac_table[i]].ok)
                {
                    return 0;
                }
            }
            j->p = end;
            j->end = data + bytes;
            return 1;
        }
        at += 2 + len;
    }
    return 0;
}

/* goes on after the next restart marker */
static void restart(struct jpg *j, int *last_dc)
{
    j->bits = 0;
    j->nbits = 0;
    j->dead = 0;
    while (j->p + 1 < j->end
           && !(j->p[0] == 0xFF && j->p[1] >= M_RST0 && j->p[1] <= M_RST7))
    {
        j->p++;
    }
    if (j->p + 1 < j->end)
    {
        j->p += 2;
    }
    last_dc[0] = last_dc[1] = last_dc[2] = 0;
}

/*
 * The inverse DCT by its definition, in two passes. There are faster ways, but
 * a thumbnail has only some 600 blocks.
 */
static void idct(const int32_t *in, uint8_t *out, int stride)
{
    /* cos((2x+1)u pi/16) * (u ? 1 : 1/sqrt 2) / 2 * 8192 */
    static const int16_t cosine[8][8] = {
        { 2896, 4017, 3784, 3406, 2896, 2276, 1567, 799 },
        { 2896, 3406, 1567, -799, -2896, -4017, -3784, -2276 },
        { 2896, 2276, -1567, -4017, -2896, 799, 3784, 3406 },
        { 2896, 799, -3784, -2276, 2896, 3406, -1567, -4017 },
        { 2896, -799, -3784, 2276, 2896, -3406, -1567, 4017 },
        { 2896, -2276, -1567, 4017, -2896, -799, 3784, -3406 },
        { 2896, -3406, 1567, 799, -2896, 4017, -3784, 2276 },
        { 2896, -4017, 3784, -3406, 2896, -2276, 1567, -799 }
    };
    int32_t half[64];
    for (int v = 0; v < 8; v++)
    {
        for (int x = 0; x < 8; x++)
        {
            int32_t sum = 0;
            for (int u = 0; u < 8; u++)
            {
                sum += cosine[x][u] * in[v * 8 + u];
            }
            half[v * 8 + x] = (sum + 512) >> 10;
        }
    }
    for (int x = 0; x < 8; x++)
    {
        for (int y = 0; y < 8; y++)
        {
            int32_t sum = 0;
            for (int v = 0; v < 8; v++)
            {
                sum += cosine[y][v] * half[v * 8 + x];
            }
            sum = ((sum + 32768) >> 16) + 128;
            out[y * stride + x] = sum < 0 ? 0 : sum > 255 ? 255 : sum;
        }
    }
}

static inline int clamp8(int v)
{
    return v < 0 ? 0 : v > 255 ? 255 : v;
}

int jpg_small(const uint8_t *data, int bytes, uint8_t *rgb, int *pw, int *ph,
              void *work)
{
    struct jpg *j = work;
    int32_t *coef = (int32_t *) (j + 1);
    int last_dc[3] = { 0, 0, 0 }, until_restart;
    if (!read_headers(j, data, bytes) || j->w > 320 || j->h > 240)
    {
        return 0;
    }
    int mcu_w = 8 * j->h_samples[0], mcu_h = 8 * j->v_samples[0];
    until_restart = j->restart_every;
    for (int mcu_y = 0; mcu_y < j->h; mcu_y += mcu_h)
    {
        for (int mcu_x = 0; mcu_x < j->w; mcu_x += mcu_w)
        {
            uint8_t luma[4][64], chroma[2][64];
            if (j->restart_every && !until_restart--)
            {
                restart(j, last_dc);
                until_restart = j->restart_every - 1;
            }
            for (int comp = 0; comp < 3; comp++)
            {
                for (int block = 0;
                     block < j->h_samples[comp] * j->v_samples[comp]; block++)
                {
                    memset(coef, 0, 64 * 4);
                    int nbits = next_symbol(j, &j->dc[j->dc_table[comp]]);
                    if (nbits > 11)
                    {
                        return 0;
                    }
                    last_dc[comp] =
                        (int16_t) (last_dc[comp] + next_value(j, nbits));
                    coef[0] =
                        last_dc[comp] * j->quant_tables[j->quant[comp]][0];
                    for (int i = 1; i < 64; i++)
                    {
                        int symbol = next_symbol(j, &j->ac[j->ac_table[comp]]),
                            zeros = symbol >> 4;
                        nbits = symbol & 15;
                        if (!nbits)
                        {
                            if (zeros != 15)
                            {
                                break;
                            }
                            i += 15;
                            continue;
                        }
                        i += zeros;
                        if (i > 63 || nbits > 10)
                        {
                            return 0;
                        }
                        coef[zigzag[i]] = next_value(j, nbits)
                                          * j->quant_tables[j->quant[comp]][i];
                    }
                    for (int i = 0; i < 64; i++)
                    {
                        coef[i] = coef[i] < -16384  ? -16384
                                  : coef[i] > 16384 ? 16384
                                                    : coef[i];
                    }
                    idct(coef, comp ? chroma[comp - 1] : luma[block], 8);
                }
            }
            if (j->dead > 64)
            {
                return 0;
            }
            for (int y = 0; y < mcu_h && mcu_y + y < j->h; y++)
            {
                for (int x = 0; x < mcu_w && mcu_x + x < j->w; x++)
                {
                    int yy = luma[(y >> 3) * j->h_samples[0] + (x >> 3)]
                                 [(y & 7) * 8 + (x & 7)];
                    int at = (y / j->v_samples[0]) * 8 + x / j->h_samples[0],
                        cb = chroma[0][at] - 128, cr = chroma[1][at] - 128;
                    uint8_t *to = rgb + ((mcu_y + y) * j->w + mcu_x + x) * 3;
                    to[0] = clamp8(yy + ((91881 * cr + 32768) >> 16));
                    to[1] =
                        clamp8(yy - ((22554 * cb + 46802 * cr + 32768) >> 16));
                    to[2] = clamp8(yy + ((116130 * cb + 32768) >> 16));
                }
            }
        }
    }
    *pw = j->w;
    *ph = j->h;
    return 1;
}

/*
 * Takes the picture out of the thumbnail, turns it upright, and stretches it to
 * a square, between four pixels each.
 */
void thumb_square(const struct cr2pic *pic, const uint8_t *rgb, int w, int h,
                  uint8_t *out, int size)
{
    /* the picture's own shape inside the 4:3 thumbnail */
    int pic_h = w * pic->h / pic->w, top = 0;
    if (pic_h < h)
    {
        top = (h - pic_h + 1) / 2;
    }
    else
    {
        pic_h = h;
    }
    if (top + pic_h > h)
    {
        pic_h = h - top;
    }
    /* not the bar's soft edge */
    if (pic_h > 4 && top)
    {
        top++;
        pic_h -= 2;
    }
    for (int out_y = 0; out_y < size; out_y++)
    {
        for (int out_x = 0; out_x < size; out_x++)
        {
            /* where it is in the picture as the sensor saw it */
            int pic_x = out_x, pic_y = out_y;
            if (pic->orientation == 6)
            {
                pic_x = out_y;
                pic_y = size - 1 - out_x;
            }
            else if (pic->orientation == 8)
            {
                pic_x = size - 1 - out_y;
                pic_y = out_x;
            }
            else if (pic->orientation == 3)
            {
                pic_x = size - 1 - out_x;
                pic_y = size - 1 - out_y;
            }
            int fx = ((2 * pic_x + 1) * w * 128) / size - 128,
                fy = ((2 * pic_y + 1) * pic_h * 128) / size - 128;
            fx = fx < 0 ? 0 : fx;
            fy = fy < 0 ? 0 : fy;
            int x = fx >> 8, y = fy >> 8, next_x = x + 1 < w ? x + 1 : x,
                next_y = y + 1 < pic_h ? y + 1 : y;
            fx &= 255;
            fy &= 255;
            const uint8_t *row = rgb + (top + y) * w * 3,
                          *next_row = rgb + (top + next_y) * w * 3;
            for (int colour = 0; colour < 3; colour++)
            {
                *out++ = ((row[x * 3 + colour] * (256 - fx)
                           + row[next_x * 3 + colour] * fx)
                              * (256 - fy)
                          + (next_row[x * 3 + colour] * (256 - fx)
                             + next_row[next_x * 3 + colour] * fx)
                                * fy
                          + 32768)
                         >> 16;
            }
        }
    }
}
