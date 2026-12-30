/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef XMP_H
#define XMP_H

/* writes a sidecar with these keywords to out. Its length; 0: doesn't fit */
int xmp_make(char *out, int size, const char *const *tags, int ntags);

#endif
