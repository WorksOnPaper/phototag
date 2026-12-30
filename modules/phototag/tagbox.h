/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TAGBOX_H
#define TAGBOX_H

/*
 * Messages over Canon's screen, for some seconds. stop is asked meanwhile, and
 * takes the message away at once when it returns 1.
 */
void tagbox_message(int (*stop)(), const char *fmt, ...);

/* a photo's number (4 digits) and its tags, the surest first */
void tagbox_tags(int (*stop)(), const char *number, const char *const *tags,
                 int ntags);

#endif
