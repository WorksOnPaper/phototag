/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "xmp.h"

/* appends s; 0: doesn't fit */
static int put(char *out, int size, int *len, const char *s, int escape)
{
    for (; *s; s++)
    {
        const char *r = 0;
        char one[2] = { *s, 0 };
        if (escape)
        {
            r = *s == '&'   ? "&amp;"
                : *s == '<' ? "&lt;"
                : *s == '>' ? "&gt;"
                            : 0;
        }
        if (!r)
        {
            r = one;
        }
        int n = strlen(r);
        if (*len + n + 1 > size)
        {
            return 0;
        }
        memcpy(out + *len, r, n + 1);
        *len += n;
    }
    return 1;
}

/* clang-format off */
static const char xmp_begin[] =
    "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\""
    " x:xmptk=\"Magic Lantern phototag\">\n"
    " <rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">\n"
    "  <rdf:Description rdf:about=\"\""
    " xmlns:dc=\"http://purl.org/dc/elements/1.1/\">\n";
static const char xmp_end[] =
    "  </rdf:Description>\n"
    " </rdf:RDF>\n"
    "</x:xmpmeta>\n";
/* clang-format on */

int xmp_make(char *out, int size, const char *const *tags, int ntags)
{
    int len = 0;
    int ok = put(out, size, &len, xmp_begin, 0);
    if (ntags)
    {
        ok = ok && put(out, size, &len, "   <dc:subject>\n    <rdf:Bag>\n", 0);
        for (int i = 0; i < ntags; i++)
        {
            ok = ok && put(out, size, &len, "     <rdf:li>", 0)
                 && put(out, size, &len, tags[i], 1)
                 && put(out, size, &len, "</rdf:li>\n", 0);
        }
        ok =
            ok && put(out, size, &len, "    </rdf:Bag>\n   </dc:subject>\n", 0);
    }
    ok = ok && put(out, size, &len, xmp_end, 0);
    return ok ? len : 0;
}
