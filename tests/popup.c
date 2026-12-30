/* The box with tags goes away, and Canon's screen is as it should be. */
#include "sources.h"
#include "words.h"

static uint32_t layer_info[6] = { 0, 0, 0, 0, 960, 540 };
static int now = 0;
static int sleeps = 0;
static int paint_at; /* Canon paints another screen at this sleep */
static int press_at; /* and the shutter button is pressed at this one */

/* a screen that is different everywhere, and for each seed */
static void canon_paints(uint32_t seed)
{
    for (int i = 0; i < COUNT(layer_px); i++)
    {
        layer_px[i] = seed = seed * 1664525 + 1013904223;
    }
}

int is_play_mode()
{
    return 0;
}

int get_ms_clock()
{
    return now;
}

void msleep(int ms)
{
    now += ms;
    ml_refresh();
    sleeps++;
    if (sleeps == paint_at)
    {
        canon_paints(77);
    }
    if (sleeps == press_at)
    {
        half = 1;
    }
}

static void check(const char *what, int ntags)
{
    static uint32_t wanted[COUNT(layer_px)];
    sleeps = 0;
    shown = 0;
    half = 0;
    canon_paints(paint_at >= 0 ? 77 : 5);
    memcpy(wanted, layer_px, sizeof(wanted));
    canon_paints(5);

    int start = now;
    tagbox_tags(must_stop, "6745", words, ntags);
    ml_refresh();
    int same = !memcmp(wanted, layer_px, sizeof(wanted));
    int left = !!memchr(ml_px, COLOR_WHITE, sizeof(ml_px));
    printf("%s: %s, %d ms, shown %d times, %s\n", what,
           same ? "screen as it should be" : "DIFFERENT", now - start, shown,
           left ? "LEFT in ML's buffer" : "ML's buffer clean");
    paint_at = press_at = -1;
}

int main()
{
    rgb_vram_info = layer_info;
    paint_at = press_at = -1;
    check("one tag", 1);
    check("twelve tags", 12);
    paint_at = 30;
    check("another screen meanwhile", 12);
    paint_at = 82;
    check("another screen at the end", 12);
    press_at = 10;
    check("the shutter button", 12);
    lv = 1;
    check("LiveView", 12);
    return 0;
}
