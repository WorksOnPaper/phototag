/*
 * Photos as they come while shooting. The clock is made up, so an hour takes a
 * second.
 *
 *     shooting WHAT NUMBER SHOTS INTERVAL FIRST END MENU TAGS
 *
 * NUMBER    the file number when the camera starts
 * SHOTS     photos that are taken, INTERVAL ms apart, the first at FIRST ms
 * END       when the test is over, ms
 * MENU      ML's menu is opened at this time, ms; 0: never
 * TAGS      the setting Photo tags, 1 or 0
 *
 * WHAT is a name, and some of them do more:
 * off       the camera is switched off at END
 * halfoff   the same, and the button is half pressed since the first sidecar
 * cut       the same as off, and the power is gone as soon as ML has called the
 *           modules: the task gets no more time
 * late      IMG_5001.TMP becomes IMG_5001.CR2 at 20 s: the camera was slow
 * play      as on the 6D Mark II, where ML's menu is open over Canon's playback
 * set       the same, and 20 s after the menu was opened, SET is pressed on
 *           "Whole card"
 * half      the shutter button is half pressed from the first sidecar until
 *           100 s
 */
#include "sources.h"

static int now;
static int shots;
static int next_shot;
static int interval;
static int nshots;
static int end_at;
static int menu_at;
static int set_at;
static int renamed;
static int awake_at_work;
static const char *what;

int is_play_mode()
{
    return menu_shown && (streq(what, "play") || streq(what, "set"));
}

int get_ms_clock()
{
    return now;
}

void msleep(int ms)
{
    now += ms;
    if (now >= next_shot && shots < nshots)
    {
        card.file_number++;
        shots++;
        next_shot = now + interval;
    }
    if (ms == 20)
    {
        /* between two photos of a batch */
        awake_at_work |= kept_awake;
    }
    if (menu_at && now >= menu_at)
    {
        menu_shown = 1;
        set_at = menu_at + 20000;
        menu_at = 0;
    }
    if (streq(what, "set") && set_at && now >= set_at)
    {
        set_at = 0;
        whole_card_select(0, 0);
    }
    if (streq(what, "late") && now >= 20000 && !renamed)
    {
        char from[300];
        renamed = 1;
        strcpy(from, P("B:/DCIM/100CANON/IMG_5001.TMP"));
        rename(from, P("B:/DCIM/100CANON/IMG_5001.CR2"));
    }
    if (streq(what, "halfoff"))
    {
        half = is_file("B:/DCIM/100CANON/IMG_5001.XMP");
    }
    if (streq(what, "half"))
    {
        half = now < 100000 && is_file("B:/DCIM/100CANON/IMG_5001.XMP");
    }
    int off =
        streq(what, "off") || streq(what, "halfoff") || streq(what, "cut");
    if (now > end_at && off)
    {
        /* as ML's ml_shutdown() */
        if (!ml_shutdown_requested)
        {
            ml_shutdown_requested = 1;
            phototag_deinit();
        }
        if (streq(what, "cut"))
        {
            /* the prohibition to sleep is gone with the power */
            printf("end: awake 0, at work %d\n", awake_at_work);
            exit(0);
        }
    }
    else if (now > end_at)
    {
        printf("end: awake %d, at work %d\n", kept_awake, awake_at_work);
        exit(0);
    }
}

int main(int argc, char **argv)
{
    assert(argc == 9);
    what = argv[1];
    card.file_number = atoi(argv[2]);
    nshots = atoi(argv[3]);
    interval = atoi(argv[4]);
    next_shot = atoi(argv[5]);
    end_at = atoi(argv[6]);
    menu_at = atoi(argv[7]);
    tag_on = atoi(argv[8]);
    phototag_init();
    phototag_task();
    printf("end: awake %d, at work %d\n", kept_awake, awake_at_work);
    return 0;
}
