/*
 * Canon's playback is opened while the whole card is being done. All of the
 * picture memory has to be given back, or a video freezes the camera.
 *
 *     playback ASK
 *
 * ASK: playback opens when the module asks for the ASKth time whether it has.
 */
#include "all.h"

/* count what is taken; what was freed is spoilt, so that using it shows */
#undef tmp_malloc
#undef tmp_free
static int held = 0;

static void *tmp_malloc(int size)
{
    char *p = malloc(size + 16);
    *(int *) p = size;
    held += size;
    return p + 16;
}

static void tmp_free(void *mem)
{
    char *p = (char *) mem - 16;
    int size = *(int *) p;
    held -= size;
    memset(p, 0xEE, size + 16);
    free(p);
}

#include "sources.h"
#include "clock.h"

static int open_at;
static int asked = 0;
static int playing = 0;
static int half_seconds = 0;

static int count_done()
{
    static const int photos[] = { 6595, 6684, 6685, 6845 };
    int n = 0;
    for (int i = 0; i < COUNT(photos); i++)
    {
        char path[60];
        snprintf(path, sizeof(path), "B:/DCIM/100CANON/IMG_%d.XMP", photos[i]);
        n += is_file(path);
    }
    return n;
}

int is_play_mode()
{
    if (++asked == open_at)
    {
        playing = 1;
        printf("opened: %d done, holds %d\n", count_done(), held);
    }
    return playing;
}

void msleep(int ms)
{
    slept_ms += ms;
    if (ms != 500)
    {
        return;
    }
    half_seconds++;
    if (playing && half_seconds % 10 == 0)
    {
        printf("playing: %d done, holds %d\n", count_done(), held);
    }
    if (half_seconds == 40)
    {
        playing = 0;
    }
    if (half_seconds > 90)
    {
        printf("end: %d done, holds %d\n", count_done(), held);
        exit(0);
    }
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    open_at = atoi(argv[1]);
    phototag_init();
    phototag_task();
    return 0;
}
