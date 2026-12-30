/* A minute with nothing to do: nothing may be written to the card. */
#include "sources.h"

static int now = 0;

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
    if (now > 60000)
    {
        exit(0);
    }
}

int main()
{
    phototag_init();
    phototag_task();
    return 0;
}
