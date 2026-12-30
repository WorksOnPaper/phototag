/* SPDX-License-Identifier: GPL-2.0-or-later */
/* size matters here, not speed */
#pragma GCC optimize("Os")

#include <dryos.h>
#include "tagalias.h"

/* a name, a zero, the English one, a zero, and so on */
static char *alias_text;
static int alias_n = 0;

void tagalias_read(const char *b, int n, char *to, int size)
{
    alias_text = to;
    alias_n = 0;
    if (n >= 3 && !memcmp(b, "\xEF\xBB\xBF", 3))
    {
        b += 3;
        n -= 3;
    }
    while (n > 0)
    {
        int len = 0, eq = -1;
        while (len < n && b[len] != '\n' && b[len])
        {
            if (b[len] == '=' && eq < 0)
            {
                eq = len;
            }
            len++;
        }
        if (eq > 0)
        {
            int a0 = 0, a1 = eq, c0 = eq + 1, c1 = len;
            while (a0 < a1 && b[a0] == ' ')
            {
                a0++;
            }
            while (a1 > a0 && b[a1 - 1] == ' ')
            {
                a1--;
            }
            while (c0 < c1 && b[c0] == ' ')
            {
                c0++;
            }
            while (c1 > c0 && (b[c1 - 1] == ' ' || b[c1 - 1] == '\r'))
            {
                c1--;
            }
            if (a1 > a0 && c1 > c0
                && alias_n + (a1 - a0) + (c1 - c0) + 2 <= size)
            {
                memcpy(alias_text + alias_n, b + a0, a1 - a0);
                alias_n += a1 - a0;
                alias_text[alias_n++] = 0;
                memcpy(alias_text + alias_n, b + c0, c1 - c0);
                alias_n += c1 - c0;
                alias_text[alias_n++] = 0;
            }
        }
        if (len < n)
        {
            len++;
        }
        b += len;
        n -= len;
    }
}

void tagalias_forget()
{
    alias_n = 0;
}

const char *tagalias_english(const char *tag)
{
    for (int i = 0; i < alias_n;)
    {
        const char *a = alias_text + i, *e = a + strlen(a) + 1;
        if (streq(a, tag))
        {
            return e;
        }
        i = e + strlen(e) + 1 - alias_text;
    }
    return tag;
}
