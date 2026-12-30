/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * A MobileNet v2 in whole numbers. It has to give the same scores on the PC and
 * on the camera.
 *
 * It is laid out for DIGIC 4: an ARM946E-S with no floating point, no SIMD and
 * 8 KB of data cache. The weights are far more than the cache holds, so each
 * filter does four pixels at a time. Values and weights are 16 bits, and the
 * channels of a pixel lie side by side, so that SMLAxy takes two from a word.
 */
#include "tagnet.h"

/* the file: a header, a table of operations, and the data they point into */
#define MAGIC 0x3147544D /* "MTG1" */
#define HEADER_SIZE 32
#define OP_SIZE 48 /* bytes of struct op in the file */
#define MAX_OPS 200

/* what a model may ask for; depthwise() has zeros for this many channels */
#define MAX_SIDE 512
#define MAX_CHANNELS 4096
#define MAX_DEPTHWISE 1024
#define MAX_SHIFT 62

/* sums below stay far from what an int holds */
#define MAX_VALUES (8 << 20)
#define MAX_WEIGHTS (32 << 20)

/* where things are in the header; offsets in it count from the data */
enum
{
    AT_SIZE = 4,
    AT_NOPS = 8,
    AT_NTAGS = 12,
    AT_NAMES = 16,
    AT_CHECKSUM = 20,
    AT_DATA_SIZE = 24
};

/* the kinds of operations, as model/convert.py numbers them */
enum
{
    OP_FIRST_CONV, /* 3 x 3 over all three colours */
    OP_POINTWISE,  /* 1 x 1 */
    OP_DEPTHWISE,  /* 3 x 3 on each channel by itself */
    OP_SAVE,       /* keep the values for a later ADD */
    OP_ADD,
    OP_POOL,           /* the average of each channel */
    OP_FULLY_CONNECTED /* a score for each tag */
};

/* the first convolution takes 3 x 3 pixels of 3 colours; 28 makes it even */
#define FIRST_WEIGHTS 27
#define FIRST_WEIGHTS_EVEN 28

struct op
{
    int32_t kind;
    int32_t in_channels, out_channels; /* channels */
    int32_t in_size, out_size;         /* the picture's side */
    int32_t stride;
    int32_t relu; /* values 0..255, or else -127..127 */

    union
    {
        /* offsets into the data. A value is scaled by mult / 2^shift */
        struct
        {
            int32_t weights, bias, mult, shift;
            int32_t limit; /* FC: a tag is on from here */
        };

        /* ADD: the factors of the two, times 65536 */
        struct
        {
            int32_t add_mult, add_saved_mult;
        };

        struct
        {
            int32_t pool_mult, pool_shift;
        };
    };
};

typedef char op_is_as_in_the_file[sizeof(struct op) == OP_SIZE ? 1 : -1];

#define MAX_OF(a, b) ((a) > (b) ? (a) : (b))

static int read_int(const uint8_t *p)
{
    return *(const int32_t *) p;
}

/* the bytes of the header, the table and the data; 0: not such a file */
static int model_size(const uint8_t *file, int bytes)
{
    if (bytes < HEADER_SIZE || read_int(file) != MAGIC)
    {
        return 0;
    }
    int nops = read_int(file + AT_NOPS);
    int data_size = read_int(file + AT_DATA_SIZE);
    if (nops < 1 || nops > MAX_OPS || data_size < 0 || data_size > bytes
        || HEADER_SIZE + nops * OP_SIZE > bytes - data_size)
    {
        return 0;
    }
    return HEADER_SIZE + nops * OP_SIZE + data_size;
}

int tagnet_intact(const uint8_t *file, int bytes)
{
    int size = model_size(file, bytes);
    uint32_t sum = 2166136261u;
    for (int at = 0; at < size; at += 4)
    {
        uint32_t word = 0;
        if (at + 4 > size)
        {
            /* the last bytes, with zeros after them */
            for (int i = size - 1; i >= at; i--)
            {
                word = word << 8 | file[i];
            }
        }
        else if (at != AT_CHECKSUM)
        {
            word = (uint32_t) read_int(file + at);
        }
        sum = (sum ^ word) * 16777619u;
    }
    return size && sum == (uint32_t) read_int(file + AT_CHECKSUM);
}

/* are these bytes of the data there? */
static int inside(int at, int len, int data_size)
{
    return at >= 0 && len >= 0 && at <= data_size && len <= data_size - at;
}

static int words_inside(int at, int n, int data_size)
{
    return at % 4 == 0 && inside(at, 4 * n, data_size);
}

/* n shifts that scale() can do */
static int shifts_inside(const uint8_t *data, int at, int n, int data_size)
{
    if (!words_inside(at, n, data_size))
    {
        return 0;
    }
    for (int i = 0; i < n; i++)
    {
        int shift = read_int(data + at + 4 * i);
        if (shift < 1 || shift > MAX_SHIFT)
        {
            return 0;
        }
    }
    return 1;
}

/*
 * Can this operation be run on values of so many channels and this side? The
 * file is from a card: whatever it says, nothing may be read or written beyond
 * our memory.
 */
static int op_fits(const struct op *op, const uint8_t *data, int data_size,
                   int channels, int side, int ntags)
{
    int in = op->in_channels;
    int out = op->out_channels;
    int nweights = 0;
    if (in != channels || op->in_size != side || out < 1 || out > MAX_CHANNELS
        || op->out_size < 1 || op->out_size > side
        || in > MAX_VALUES / (side * side)
        || out > MAX_VALUES / (op->out_size * op->out_size))
    {
        return 0;
    }
    switch (op->kind)
    {
        case OP_FIRST_CONV:
            nweights = FIRST_WEIGHTS * out;
            break;
        case OP_POINTWISE:
            /* a pixel's channels are taken two at a time */
            if (in % 2 || op->stride != 1)
            {
                return 0;
            }
            nweights = in * out;
            break;
        case OP_DEPTHWISE:
            if (out != in || in > MAX_DEPTHWISE)
            {
                return 0;
            }
            nweights = 9 * in;
            break;
        case OP_SAVE:
        case OP_ADD:
            return out == in && op->out_size == side;
        case OP_POOL:
            return out == in && op->out_size == 1 && op->pool_shift >= 1
                   && op->pool_shift <= MAX_SHIFT;
        case OP_FULLY_CONNECTED:
            return in % 2 == 0 && side == 1 && op->out_size == 1 && out == ntags
                   && inside(op->weights, in * out, data_size)
                   && words_inside(op->bias, out, data_size)
                   && words_inside(op->mult, out, data_size)
                   && shifts_inside(data, op->shift, out, data_size)
                   && words_inside(op->limit, out, data_size);
        default:
            return 0;
    }
    /* the convolutions */
    return (op->stride == 1 || op->stride == 2)
           && op->out_size == (side + op->stride - 1) / op->stride
           && inside(op->weights, nweights, data_size)
           && words_inside(op->bias, out, data_size)
           && words_inside(op->mult, out, data_size)
           && shifts_inside(data, op->shift, out, data_size);
}

int tagnet_mem(const uint8_t *file, int bytes)
{
    if (!model_size(file, bytes))
    {
        return 0;
    }
    int nops = read_int(file + AT_NOPS);
    int data_size = read_int(file + AT_DATA_SIZE);
    int ntags = read_int(file + AT_NTAGS);
    int names = read_int(file + AT_NAMES);
    int side = read_int(file + AT_SIZE);
    const uint8_t *data = file + HEADER_SIZE + nops * OP_SIZE;
    /* photo_look() puts words right after the picture, so an even side */
    if (side < 8 || side > MAX_SIDE || side % 2 || ntags < 1
        || ntags > TAGNET_MAX_TAGS || !inside(names, 1, data_size))
    {
        return 0;
    }
    /* the names end inside the file */
    while (names < data_size && data[names])
    {
        names++;
    }
    if (names == data_size)
    {
        return 0;
    }

    int channels = 3, nweights = 0, most_values = 0, most_saved = 0, saved = 0;
    const struct op *op = (const struct op *) (file + HEADER_SIZE);
    for (int i = 0; i < nops; i++, op++)
    {
        /* from the picture at the start, to the tags at the end */
        if ((i == 0) != (op->kind == OP_FIRST_CONV)
            || (i == nops - 1) != (op->kind == OP_FULLY_CONNECTED)
            || !op_fits(op, data, data_size, channels, side, ntags))
        {
            return 0;
        }
        if (op->kind == OP_POINTWISE || op->kind == OP_FULLY_CONNECTED)
        {
            nweights += op->in_channels * op->out_channels;
        }
        if (op->kind == OP_FIRST_CONV)
        {
            nweights += FIRST_WEIGHTS_EVEN * op->out_channels;
        }
        if (nweights > MAX_WEIGHTS)
        {
            return 0;
        }
        int values_in = op->in_channels * op->in_size * op->in_size,
            values_out = op->out_channels * op->out_size * op->out_size;
        if (values_in > most_values)
        {
            most_values = values_in;
        }
        if (values_out > most_values)
        {
            most_values = values_out;
        }
        if (op->kind == OP_SAVE)
        {
            saved = values_in;
            most_saved = MAX_OF(most_saved, saved);
        }
        /* only what was saved can be added, and it is as much */
        if (op->kind == OP_ADD && saved != values_in)
        {
            return 0;
        }
        channels = op->out_channels;
        side = op->out_size;
    }
    return 2 * (nweights + 2 * (most_values + 16) + most_saved) + 64;
}

int tagnet_init(struct tagnet *net, const uint8_t *file, int bytes, void *mem)
{
    if (!tagnet_mem(file, bytes))
    {
        return 0;
    }
    net->size = read_int(file + AT_SIZE);
    net->nops = read_int(file + AT_NOPS);
    net->ntags = read_int(file + AT_NTAGS);
    net->ops = (const int32_t *) (file + HEADER_SIZE);
    net->data = file + HEADER_SIZE + net->nops * OP_SIZE;
    net->names = (const char *) net->data + read_int(file + AT_NAMES);
    int16_t *to = net->weights =
        (int16_t *) (((uintptr_t) mem + 31) & ~(uintptr_t) 31);
    const struct op *op = (const struct op *) net->ops;
    int most_values = 0;
    for (int i = 0; i < net->nops; i++, op++)
    {
        int n = op->kind == OP_FIRST_CONV ? FIRST_WEIGHTS : op->in_channels;
        if (op->kind == OP_POINTWISE || op->kind == OP_FULLY_CONNECTED
            || op->kind == OP_FIRST_CONV)
        {
            for (int filter = 0; filter < op->out_channels; filter++)
            {
                const int8_t *from =
                    (const int8_t *) net->data + op->weights + filter * n;
                for (int k = 0; k < n; k++)
                {
                    *to++ = from[k];
                }
                if (n & 1)
                {
                    *to++ = 0;
                }
            }
        }
        int values_in = op->in_channels * op->in_size * op->in_size,
            values_out = op->out_channels * op->out_size * op->out_size;
        if (values_in > most_values)
        {
            most_values = values_in;
        }
        if (values_out > most_values)
        {
            most_values = values_out;
        }
    }
    most_values = (most_values + 16) & ~1;
    net->input = to;
    net->output = to + most_values;
    net->saved = to + 2 * most_values;
    return 1;
}

/* value * mult / 2^shift, to the nearest */
static inline int scale(int32_t value, int32_t mult, int32_t shift)
{
    int64_t product = (int64_t) value * mult;
    int32_t high = (int32_t) (product >> 32);
    int s = shift - 32;
    /* a factor of a half or more: a few channels */
    if (s <= 0)
    {
        return (int32_t) ((product + ((int64_t) 1 << (shift - 1))) >> shift);
    }
    /* the half added in the high word: what is below it can't change the
     * result's rounding by more than the tie */
    return (high + (1 << (s - 1))) >> s;
}

static inline int clip(int value, int low, int high)
{
    return value < low ? low : value > high ? high : value;
}

/*
 * Adds to acc the products of a filter w with four pixels x, which are stride
 * values apart. n, the number of weights, is even.
 */
static void dot4(const int16_t *w, const int16_t *x, int stride, int n,
                 int32_t acc[4])
{
#if defined(__arm__) && !defined(__thumb__)
    const int16_t *x1 = x + stride, *x2 = x1 + stride, *x3 = x2 + stride;
    int32_t a = acc[0], b = acc[1], c = acc[2], d = acc[3];
    int wv, xv;
    __asm__ volatile(
        "1: ldr %[wv], [%[w]], #4\n"
        "ldr %[xv], [%[x0]], #4\n"
        "smlabb %[a], %[wv], %[xv], %[a]\n"
        "smlatt %[a], %[wv], %[xv], %[a]\n"
        "ldr %[xv], [%[x1]], #4\n"
        "subs %[n], %[n], #2\n"
        "smlabb %[b], %[wv], %[xv], %[b]\n"
        "smlatt %[b], %[wv], %[xv], %[b]\n"
        "ldr %[xv], [%[x2]], #4\n"
        "smlabb %[c], %[wv], %[xv], %[c]\n"
        "smlatt %[c], %[wv], %[xv], %[c]\n"
        "ldr %[xv], [%[x3]], #4\n"
        "smlabb %[d], %[wv], %[xv], %[d]\n"
        "smlatt %[d], %[wv], %[xv], %[d]\n"
        "bgt 1b\n"
        : [a] "+r"(a), [b] "+r"(b), [c] "+r"(c), [d] "+r"(d), [w] "+r"(w),
          [x0] "+r"(x), [x1] "+r"(x1), [x2] "+r"(x2), [x3] "+r"(x3),
          [n] "+r"(n), [wv] "=&r"(wv), [xv] "=&r"(xv)
        :
        : "cc", "memory");
    acc[0] = a;
    acc[1] = b;
    acc[2] = c;
    acc[3] = d;
#else
    for (int k = 0; k < n; k++)
    {
        for (int p = 0; p < 4; p++)
        {
            acc[p] += w[k] * x[p * stride + k];
        }
    }
#endif
}

/* the same for one pixel */
static int32_t dot1(const int16_t *w, const int16_t *x, int n)
{
    int32_t a = 0;
    for (int k = 0; k < n; k += 2)
    {
        a += w[k] * x[k] + w[k + 1] * x[k + 1];
    }
    return a;
}

/*
 * 1 x 1: mixes the channels of a pixel. Every number of channels here is even,
 * so a pixel starts on a word.
 */
static void pointwise(const struct op *op, const uint8_t *data,
                      const int16_t *weights, const int16_t *in, int16_t *out)
{
    const int32_t *bias = (const int32_t *) (data + op->bias),
                  *mult = (const int32_t *) (data + op->mult),
                  *shift = (const int32_t *) (data + op->shift);
    int in_ch = op->in_channels, out_ch = op->out_channels,
        npixels = op->in_size * op->in_size, low = op->relu ? 0 : -127,
        high = op->relu ? 255 : 127, pixel = 0;
    for (; pixel + 4 <= npixels; pixel += 4, in += 4 * in_ch, out += 4 * out_ch)
    {
        for (int ch = 0; ch < out_ch; ch++)
        {
            int32_t sum[4] = { bias[ch], bias[ch], bias[ch], bias[ch] };
            dot4(weights + ch * in_ch, in, in_ch, in_ch, sum);
            for (int q = 0; q < 4; q++)
            {
                out[q * out_ch + ch] =
                    clip(scale(sum[q], mult[ch], shift[ch]), low, high);
            }
        }
    }
    for (; pixel < npixels; pixel++, in += in_ch, out += out_ch)
    {
        for (int ch = 0; ch < out_ch; ch++)
        {
            out[ch] =
                clip(scale(bias[ch] + dot1(weights + ch * in_ch, in, in_ch),
                           mult[ch], shift[ch]),
                     low, high);
        }
    }
}

/* 3 x 3 on each channel by itself, with zeros beyond the edges */
static void depthwise(const struct op *op, const uint8_t *data,
                      const int16_t *in, int16_t *out)
{
    static const int16_t zero[MAX_DEPTHWISE];
    const int8_t *weights = (const int8_t *) data + op->weights;
    const int32_t *bias = (const int32_t *) (data + op->bias),
                  *mult = (const int32_t *) (data + op->mult),
                  *shift = (const int32_t *) (data + op->shift);
    int nch = op->in_channels, size = op->in_size, low = op->relu ? 0 : -127,
        high = op->relu ? 255 : 127;
    for (int y = 0; y < size; y += op->stride)
    {
        for (int x = 0; x < size; x += op->stride, out += nch)
        {
            const int16_t *row[9];
            for (int v = 0; v < 3; v++)
            {
                for (int u = 0; u < 3; u++)
                {
                    int py = y + v - 1, px = x + u - 1;
                    row[v * 3 + u] =
                        py < 0 || py >= size || px < 0 || px >= size
                            ? zero
                            : in + (py * size + px) * nch;
                }
            }
            for (int ch = 0; ch < nch; ch++)
            {
                const int8_t *k = weights + ch;
                int32_t sum = bias[ch];
                sum += row[0][ch] * k[0];
                sum += row[1][ch] * k[nch];
                sum += row[2][ch] * k[2 * nch];
                k += 3 * nch;
                sum += row[3][ch] * k[0];
                sum += row[4][ch] * k[nch];
                sum += row[5][ch] * k[2 * nch];
                k += 3 * nch;
                sum += row[6][ch] * k[0];
                sum += row[7][ch] * k[nch];
                sum += row[8][ch] * k[2 * nch];
                out[ch] = clip(scale(sum, mult[ch], shift[ch]), low, high);
            }
        }
    }
}

/* 3 x 3 over the three colours: from the picture to the first channels */
static void first_conv(const struct op *op, const uint8_t *data,
                       const int16_t *weights, const uint8_t *rgb, int16_t *out)
{
    const int32_t *bias = (const int32_t *) (data + op->bias),
                  *mult = (const int32_t *) (data + op->mult),
                  *shift = (const int32_t *) (data + op->shift);
    int size = op->in_size;
    for (int y = 0; y < size; y += op->stride)
    {
        for (int x = 0; x < size; x += op->stride, out += op->out_channels)
        {
            int16_t values[FIRST_WEIGHTS_EVEN] = { 0 };
            for (int j = 0; j < 3; j++)
            {
                for (int i = 0; i < 3; i++)
                {
                    int py = y + j - 1, px = x + i - 1;
                    if (py < 0 || py >= size || px < 0 || px >= size)
                    {
                        continue;
                    }
                    const uint8_t *pixel = rgb + (py * size + px) * 3;
                    for (int ch = 0; ch < 3; ch++)
                    {
                        values[(j * 3 + i) * 3 + ch] = 2 * pixel[ch] - 255;
                    }
                }
            }
            for (int ch = 0; ch < op->out_channels; ch++)
            {
                out[ch] =
                    clip(scale(bias[ch]
                                   + dot1(weights + ch * FIRST_WEIGHTS_EVEN,
                                          values, FIRST_WEIGHTS_EVEN),
                               mult[ch], shift[ch]),
                         0, 255);
            }
        }
    }
}

int tagnet_run(struct tagnet *net, const uint8_t *rgb, int32_t *score,
               uint8_t *on, int (*stop)(void))
{
    int16_t *in = net->input, *out = net->output, *swap;
    const int16_t *weights = net->weights;
    const struct op *op = (const struct op *) net->ops;
    for (int i = 0; i < net->nops; i++, op++)
    {
        if (stop && stop())
        {
            return 0;
        }
        int nvalues = op->in_channels * op->in_size * op->in_size;
        switch (op->kind)
        {
            case OP_FIRST_CONV:
                first_conv(op, net->data, weights, rgb, out);
                weights += FIRST_WEIGHTS_EVEN * op->out_channels;
                swap = in;
                in = out;
                out = swap;
                break;
            case OP_POINTWISE:
                pointwise(op, net->data, weights, in, out);
                weights += op->in_channels * op->out_channels;
                swap = in;
                in = out;
                out = swap;
                break;
            case OP_DEPTHWISE:
                depthwise(op, net->data, in, out);
                swap = in;
                in = out;
                out = swap;
                break;
            case OP_SAVE:
                for (int k = 0; k < nvalues; k++)
                {
                    net->saved[k] = in[k];
                }
                break;
            case OP_ADD:
                for (int k = 0; k < nvalues; k++)
                {
                    in[k] = clip((in[k] * op->add_mult
                                  + net->saved[k] * op->add_saved_mult + 32768)
                                     >> 16,
                                 -127, 127);
                }
                break;
            case OP_POOL:
                for (int ch = 0; ch < op->in_channels; ch++)
                {
                    int32_t sum = 0;
                    for (int k = ch; k < nvalues; k += op->in_channels)
                    {
                        sum += in[k];
                    }
                    out[ch] =
                        clip(scale(sum, op->pool_mult, op->pool_shift), 0, 255);
                }
                swap = in;
                in = out;
                out = swap;
                break;
            case OP_FULLY_CONNECTED:
            {
                const int32_t *bias = (const int32_t *) (net->data + op->bias),
                              *mult = (const int32_t *) (net->data + op->mult),
                              *shift =
                                  (const int32_t *) (net->data + op->shift),
                              *limit =
                                  (const int32_t *) (net->data + op->limit);
                for (int ch = 0; ch < op->out_channels; ch++)
                {
                    int32_t sum = bias[ch]
                                  + dot1(weights + ch * op->in_channels, in,
                                         op->in_channels);
                    score[ch] = scale(sum, mult[ch], shift[ch]);
                    on[ch] = sum >= limit[ch];
                }
            }
        }
    }
    return 1;
}
