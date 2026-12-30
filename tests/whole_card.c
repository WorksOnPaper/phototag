/* The whole card, and photos that are taken meanwhile. */
#include "sources.h"
#include "clock.h"

static int half_seconds = 0;

int is_play_mode()
{
    return 0;
}

void msleep(int ms)
{
    slept_ms += ms;
    if (ms == 500)
    {
        half_seconds++;
    }
    if (half_seconds == 20)
    {
        card.file_number = 5009;
    }
    if (half_seconds > 120)
    {
        ml_shutdown_requested = 1;
    }
}

int main()
{
    phototag_init();
    phototag_task();
    return 0;
}
