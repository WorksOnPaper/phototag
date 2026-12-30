/* The lines of tags: any number of them, in both ways to show them. */
#include "sources.h"
#include "words.h"

int is_play_mode()
{
    return 0;
}

int get_ms_clock()
{
    return 0;
}

void msleep(int ms)
{
}

static void check(int font, int size, int width, int max_lines, int max_width,
                  const char *const *tags, int ntags)
{
    char text[260];
    memset(text, '#', sizeof(text));
    tags_to_lines(text, size, font, width, max_lines, "6745", tags, ntags);
    assert((int) strlen(text) < size);

    int lines = 0;
    for (const char *p = text; *p; lines++)
    {
        char line[200];
        p = next_line(p, line, sizeof(line));
        if (bmp_string_width(font, line) > max_width)
        {
            printf("WIDE %d: %s\n", bmp_string_width(font, line), line);
        }
    }
    assert(lines <= max_lines);

    /* what is shown and what is counted make up all of them */
    int shown = 1;
    for (const char *p = text; *p; p++)
    {
        shown += *p == ',';
    }
    const char *more = strstr(text, " +");
    if (more)
    {
        shown += atoi(more + 2);
    }
    if (strchr(text, ':') && shown != ntags)
    {
        printf("COUNT %d, not %d: %s\n", shown, ntags, text);
    }
}

int main()
{
    int n = COUNT(words);
    for (int ntags = 1; ntags <= n; ntags++)
    {
        for (int first = 0; first < n; first++)
        {
            const char *tags[COUNT(words)];
            for (int i = 0; i < ntags; i++)
            {
                tags[i] = words[(first + i) % n];
            }
            check(BOX_FONT, 260, BOX_TEXT_WIDTH, BOX_LINES, 616, tags, ntags);
            check(FONT_LARGE, NOTIFY_LETTERS, NOTIFY_TEXT_WIDTH, NOTIFY_LINES,
                  640, tags, ntags);
        }
    }
    puts("ok");
    return 0;
}
