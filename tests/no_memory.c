/*
 * Two photos are taken while the camera is short of memory. They have to get
 * their tags once there is some again, and the log must not fill up meanwhile.
 *
 *     no_memory KIND SECONDS
 *
 * KIND is what can't be had: list, io, model or picture.
 * SECONDS is how long that lasts, counted from the start.
 */
#include "all.h"

static int lacks(const char *kind);

/* the module's allocations; the mock's own ones are compiled already */
#undef fio_malloc
#undef tmp_malloc
#define fio_malloc(n) (lacks("io") ? 0 : (malloc) (n))
#define tmp_malloc(n) \
    (lacks((n) > 400000 ? "model" : "picture") ? 0 : (malloc) (n))
#define malloc(n) (lacks("list") ? 0 : (malloc) (n))
#include "sources.h"
#undef malloc

#define SHOT_AT 10000 /* ms */
#define CAMERA_OFF 400000

static int now;
static const char *lacking;
static int lacking_until;

static int lacks(const char *kind)
{
    return now < lacking_until && !strcmp(kind, lacking);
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
    if (now >= SHOT_AT)
    {
        card.file_number = 6685;
    }
    if (now >= CAMERA_OFF)
    {
        ml_shutdown_requested = 1;
    }
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    lacking = argv[1];
    lacking_until = atoi(argv[2]) * 1000;
    card.file_number = 6683;
    phototag_init();
    phototag_task();
    taglog_flush();
    return 0;
}
