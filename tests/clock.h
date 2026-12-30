/* A clock that goes on by itself, and jumps ahead instead of sleeping. */
#include <time.h>

static int slept_ms = 0;

int get_ms_clock()
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return slept_ms + t.tv_sec % 1000 * 1000 + t.tv_nsec / 1000000;
}
