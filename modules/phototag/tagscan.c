/* SPDX-License-Identifier: GPL-2.0-or-later */
/* size matters here, not speed */
#pragma GCC optimize("Os")

#include <dryos.h>
#include <property.h>
#include <fio-ml.h>
#include <fileprefix.h>
#include <lens.h>
#include <mem.h>
#include <menu.h>
#include <powersave.h>
#include <propvalues.h>
#include <shoot.h>
#include <timer.h>
#include "tagalias.h"
#include "tagbox.h"
#include "taglog.h"
#include "tagmodel.h"
#include "tagphoto.h"
#include "tagscan.h"

extern int is_play_mode();

#define BATCH 100
#define MAX_FOLDERS 20

/*
 * How long the camera has to rest after a photo, in calls of
 * tagscan_new_photos(), so 3 s. A single photo is written by then.
 */
#define REST_CALLS 6
#define REST_CALLS_NO_MEMORY 60

/*
 * After a burst the camera goes on writing for a while, and a photo's file may
 * not be there yet when its turn comes. The others are done meanwhile, and it
 * is looked for again, for this long after the last shot, or after it was
 * first missed if shooting goes on. A file that isn't there by then never will
 * be: only a JPEG was taken, or the photo was deleted.
 */
#define FILE_WAIT 60000 /* ms */

/*
 * At the start, the photos with the last numbers are looked at once more: they
 * may have been taken while the camera was starting, or have been waiting when
 * it was switched off.
 */
#define LOOK_BACK 20

/*
 * Being short of memory passes: Canon needs it for a while. The photos then
 * have to wait, and not go without tags. After this many failures in a row it
 * is likely to last: new photos are tried less often, the whole card is given
 * up.
 */
#define MAX_FAILURES 10
#define NO_MEMORY_WAIT 2000 /* ms */

volatile int tagscan_busy = 0;
volatile int tagscan_stop = 0;
int tagscan_done = 0;

/* there only while there are photos to look at */
static struct work
{
    struct photo photos[BATCH];
    int nphotos;
    char xmp[2048];
    struct tagnames names;
} *work = 0;

/* photos up to this file number are done */
static int last_number;

/* the newest file number that was seen, and when it came, ms */
static int newest_number;
static int shot_at;

/* the first photo whose file is missing, and since when, ms */
static struct
{
    char path[PHOTO_PATH];
    int since;
} missing;

/* no photo has been taken since the start: the ones done are old */
static int catching_up = 1;

/* has there been work since the log last went to the card? */
static int worked = 0;

/* is the camera kept from switching itself off? */
static int awake = 0;

/* is the whole card being done, and not the new photos? */
static int in_whole_card = 0;

/* times in a row that there wasn't enough memory */
static int memory_failures = 0;

/* sums for the log, ms */
static struct
{
    int photos;
    int ms[TIMES];
    int load;
    int slowest;
} sum;

static int new_photo_taken()
{
    return tag_on && get_shooting_card()->file_number != last_number;
}

/* a new photo that can be done now: in ML's menu it waits */
static int new_photo_waits()
{
    return new_photo_taken() && !gui_menu_shown();
}

/* does something else need the camera, or is it to stop? */
static int must_stop()
{
    return (in_whole_card && new_photo_waits()) || get_halfshutter_pressed()
           || is_play_mode() || ml_shutdown_requested || (lv && is_movie_mode())
           || tagscan_stop;
}

static int whole_card_goes_on()
{
    return !tagscan_stop && !ml_shutdown_requested
           && memory_failures < MAX_FAILURES;
}

static void memory_failed()
{
    if (!memory_failures)
    {
        taglog("not enough memory: trying again later");
    }
    worked = 1;
    memory_failures++;
    msleep(NO_MEMORY_WAIT);
}

/* Canon's switch doesn't count who asked, so the one who did has to know */
static void keep_awake(int on)
{
    if (on && !awake)
    {
        powersave_prohibit();
    }
    if (!on && awake)
    {
        powersave_permit();
    }
    awake = on;
}

static int open_work()
{
    /* this is tried twice a second: once in the log is enough */
    static int told = 0;
    if (!work)
    {
        work = malloc(sizeof(*work));
    }
    if (!work && !told)
    {
        taglog("not enough memory for the list of photos: trying again");
    }
    told = !work;
    return work != 0;
}

void tagscan_release()
{
    if (work)
    {
        free(work);
    }
    work = 0;
    tagalias_forget();
}

static void log_sums(const char *what, int took)
{
    int n = sum.photos;
    const int *ms = sum.ms;
    if (n)
    {
        int all =
            ms[TIME_READ] + ms[TIME_PICTURE] + ms[TIME_MODEL] + ms[TIME_WRITE];
        taglog("%s: %d in %d.%d s, loading the model %d ms of that; "
               "on average %d ms = read %d + picture %d + model %d + write %d; "
               "the slowest %d ms",
               what, n, took / 1000, took % 1000 / 100, sum.load, all / n,
               ms[TIME_READ] / n, ms[TIME_PICTURE] / n, ms[TIME_MODEL] / n,
               ms[TIME_WRITE] / n, sum.slowest);
    }
    memset(&sum, 0, sizeof(sum));
}

static void count(const struct photo *p)
{
    int all = 0;
    for (int i = 0; i < TIMES; i++)
    {
        sum.ms[i] += p->ms[i];
        all += p->ms[i];
    }
    sum.slowest = MAX(sum.slowest, all);
    sum.photos++;
    tagscan_done++;
}

/* may the camera still write this photo? */
static int may_still_come(const struct photo *p, int is_first)
{
    int now = get_ms_clock();
    if (now - shot_at >= FILE_WAIT)
    {
        return 0;
    }
    if (!is_first)
    {
        return 1;
    }
    if (!streq(missing.path, p->path))
    {
        memcpy(missing.path, p->path, PHOTO_PATH);
        missing.since = now;
    }
    return now - missing.since < FILE_WAIT;
}

/*
 * Works on the list of photos. Returns how many are finished, counted from the
 * first one. The rest stay for later: it was interrupted, there wasn't enough
 * memory, or (with wait_for_files) the camera hasn't written a photo yet. Those
 * after such a photo are done all the same, and found done the next time.
 *
 * last_done is the last photo that got its tags now, or 0.
 *
 * The model is loaded for the first photo that needs it. With nothing to do,
 * the card is only asked whether files are there.
 */
static int do_batch(int wait_for_files, const struct photo **last_done)
{
    int n = 0;
    int first_missing = -1;
    int was_awake = awake;
    uint8_t *io = 0;
    enum tagmodel_state model = TAGMODEL_READY;
    enum photo_result result = PHOTO_DONE;

    for (; n < work->nphotos; n++)
    {
        struct photo *p = &work->photos[n];
        char sidecar[PHOTO_PATH];
        photo_sidecar(sidecar, p->path);
        if (is_file(sidecar))
        {
            continue;
        }
        if (!photo_is_there(p))
        {
            if (wait_for_files && may_still_come(p, first_missing < 0)
                && first_missing < 0)
            {
                first_missing = n;
            }
            continue;
        }
        if (!io)
        {
            io = fio_malloc(PHOTO_IO_SIZE);
            if (!io)
            {
                result = PHOTO_NO_MEMORY;
                break;
            }
            tagscan_busy = 1;
            worked = 1;
            /* a long burst takes longer than Canon waits */
            keep_awake(1);
            int start = get_ms_clock();
            model = tagmodel_load(&work->names);
            sum.load += get_ms_clock() - start;
            if (model != TAGMODEL_READY)
            {
                break;
            }
        }
        result = photo_look(p, io, must_stop);
        if (result == PHOTO_INTERRUPTED || result == PHOTO_NO_MEMORY)
        {
            break;
        }
        memory_failures = 0;
        if (result == PHOTO_DONE
            && photo_write(p, &work->names, work->xmp, sizeof(work->xmp)))
        {
            count(p);
            *last_done = p;
        }
        msleep(20);
    }
    if (io)
    {
        fio_free(io);
        tagmodel_unload();
        tagscan_busy = 0;
        keep_awake(was_awake);
    }

    if (model == TAGMODEL_NO_MEMORY || result == PHOTO_NO_MEMORY)
    {
        memory_failed();
    }
    /* without a model there is nothing to wait for */
    if (model == TAGMODEL_NONE)
    {
        return work->nphotos;
    }
    return first_missing < 0 ? n : first_missing;
}

static void add_photo(const char *folder, const char *name)
{
    if (work->nphotos >= BATCH
        || strlen(folder) + strlen(name) + 2 > PHOTO_PATH)
    {
        return;
    }
    struct photo *p = &work->photos[work->nphotos++];
    memset(p, 0, sizeof(*p));
    snprintf(p->path, sizeof(p->path), "%s/%s", folder, name);
}

/* moves the last photo to its place: the card lists them in any order */
static void sort_last()
{
    struct photo *photos = work->photos;
    for (int i = work->nphotos - 1;
         i > 0 && strcmp(photos[i - 1].path, photos[i].path) > 0; i--)
    {
        char path[PHOTO_PATH];
        memcpy(path, photos[i].path, PHOTO_PATH);
        memcpy(photos[i].path, photos[i - 1].path, PHOTO_PATH);
        memcpy(photos[i - 1].path, path, PHOTO_PATH);
    }
}

static int is_cr2(const struct file_info *info)
{
    int len = strlen(info->name);
    return !(info->mode & ATTR_DIRECTORY) && len >= 5 && len <= 12
           && streq(info->name + len - 4, ".CR2") && info->name[0] != '.';
}

/*
 * Lists the photos of a folder that have no sidecar and come after the path
 * last: the first BATCH of them, by name.
 */
static void list_folder(const char *folder, const char *last)
{
    work->nphotos = 0;
    struct fio_file *file = alloc_fio_file();
    if (!file)
    {
        return;
    }
    struct fio_dirent *dir = FIO_FindFirstEx(folder, file);
    if (IS_ERROR(dir))
    {
        free(file);
        return;
    }
    do
    {
        struct file_info info = convert_fio_file_info(file);
        char path[PHOTO_PATH], sidecar[PHOTO_PATH];
        if (!is_cr2(&info))
        {
            continue;
        }
        snprintf(path, sizeof(path), "%s/%s", folder, info.name);
        if (strcmp(path, last) <= 0)
        {
            continue;
        }
        /* not one of the first BATCH: the card needn't be asked about it */
        int full = work->nphotos == BATCH;
        if (full && strcmp(path, work->photos[BATCH - 1].path) > 0)
        {
            continue;
        }
        photo_sidecar(sidecar, path);
        if (is_file(sidecar))
        {
            continue;
        }
        if (full)
        {
            work->nphotos--;
        }
        add_photo(folder, info.name);
        sort_last();
    } while (FIO_FindNextEx(dir, file) == 0);
    FIO_FindClose(dir);
    free(file);
}

/* shows a photo's tags */
static void show_photo(const struct photo *p)
{
    const char *tags[PHOTO_MAX_TAGS];
    char number[5];
    /* not what was only caught up with, nor over a picture being taken */
    if (!show_tags || !p || catching_up || must_stop())
    {
        return;
    }
    if (!p->ntags)
    {
        return;
    }
    for (int i = 0; i < p->ntags; i++)
    {
        tags[i] = tagalias_english(tagmodel_name(&work->names, p->tag[i]));
    }
    /* "1234" of "IMG_1234.CR2" */
    memcpy(number, photo_file_name(p) + 4, 4);
    number[4] = 0;
    tagbox_tags(must_stop, number, tags, p->ntags);
}

/* lists the photos taken since last_number, the first BATCH of them */
static void list_new_photos()
{
    /* the numbers began again: only the last ones are surely new */
    if (newest_number < last_number)
    {
        last_number = MAX(0, newest_number - BATCH);
    }
    work->nphotos = 0;
    for (int i = last_number + 1; i <= newest_number; i++)
    {
        char name[16];
        if (work->nphotos == BATCH)
        {
            break;
        }
        snprintf(name, sizeof(name), "%s%04d.CR2", get_file_prefix(), i);
        add_photo(get_dcim_dir(), name);
    }
}

/*
 * Does the photos taken since last_number, once the camera has rested. Returns
 * 1 while the whole card has to wait: for new photos, or for the camera.
 */
static int do_new_photos()
{
    static int rested = 0;
    int number = get_shooting_card()->file_number;

    /* nothing is newer than these: must_stop() isn't to look for it */
    int was_in_whole_card = in_whole_card;
    in_whole_card = 0;

    /*
     * ML's menu keeps new photos waiting, so that no tags show up over it.
     * The whole card goes on meanwhile, on cameras where that menu isn't open
     * over Canon's playback: its count is watched there.
     */
    int stop = must_stop();
    int wait = stop || gui_menu_shown();
    int rest =
        memory_failures < MAX_FAILURES ? REST_CALLS : REST_CALLS_NO_MEMORY;
    if (number != newest_number)
    {
        newest_number = number;
        shot_at = get_ms_clock();
        catching_up = 0;
        rested = 0;
    }
    else if (wait)
    {
        rested = 0;
    }
    else if (!tag_on)
    {
        last_number = newest_number;
    }
    else if (newest_number != last_number && ++rested >= rest)
    {
        list_new_photos();
        int start = get_ms_clock();
        const struct photo *last_done = 0;
        int finished = do_batch(1, &last_done);
        if (!was_in_whole_card)
        {
            log_sums("new photos", get_ms_clock() - start);
        }
        show_photo(last_done);
        last_number += finished;
        /* there are more than fit into a list: go on with them at once */
        rested = finished == work->nphotos ? rest : 0;
    }
    in_whole_card = was_in_whole_card;
    return stop || new_photo_waits();
}

void tagscan_start()
{
    newest_number = get_shooting_card()->file_number;
    last_number = MAX(0, newest_number - LOOK_BACK);
    /* those are all written */
    shot_at = get_ms_clock() - FILE_WAIT;
}

static void flush_log()
{
    if (worked)
    {
        taglog_flush();
    }
    worked = 0;
}

void tagscan_new_photos()
{
    if (get_shooting_card()->file_number == last_number || !open_work())
    {
        return;
    }
    do_new_photos();
    if (!new_photo_taken())
    {
        tagscan_release();
    }
    /* also while a photo is waited for, but not when the camera is wanted */
    if (!must_stop())
    {
        flush_log();
    }
}

/* the folders with photos, such as "B:/DCIM/100CANON" */
static int list_folders(char folders[][PHOTO_PATH])
{
    int n = 0;
    char root[16];
    snprintf(root, sizeof(root), "%s", get_dcim_dir());
    char *slash = strchr(root, '/');
    if (slash)
    {
        *slash = 0;
    }
    int len = strlen(root);
    snprintf(root + len, sizeof(root) - len, "/DCIM");

    struct fio_file *file = alloc_fio_file();
    if (!file)
    {
        return 0;
    }
    struct fio_dirent *dir = FIO_FindFirstEx(root, file);
    if (!IS_ERROR(dir))
    {
        do
        {
            struct file_info info = convert_fio_file_info(file);
            if (!(info.mode & ATTR_DIRECTORY) || info.name[0] == '.'
                || strlen(info.name) != 8)
            {
                continue;
            }
            if (n == MAX_FOLDERS)
            {
                taglog("more than %d folders: the rest is left out", n);
                break;
            }
            snprintf(folders[n++], PHOTO_PATH, "%s/%s", root, info.name);
        } while (FIO_FindNextEx(dir, file) == 0);
        FIO_FindClose(dir);
    }
    free(file);
    return n;
}

static void do_folder(const char *folder)
{
    char last[PHOTO_PATH] = "";
    while (whole_card_goes_on())
    {
        list_folder(folder, last);
        if (!work->nphotos)
        {
            break;
        }
        const struct photo *last_done = 0;
        int finished = do_batch(0, &last_done);
        if (finished)
        {
            snprintf(last, sizeof(last), "%s", work->photos[finished - 1].path);
        }
        /*
         * The new ones go first. While something else has the camera, it may
         * switch itself off: the card is then gone on with at the next start.
         */
        while (whole_card_goes_on() && do_new_photos())
        {
            keep_awake(0);
            msleep(500);
        }
        keep_awake(1);
    }
}

int tagscan_whole_card()
{
    if (!open_work())
    {
        return 0;
    }
    char folders[MAX_FOLDERS][PHOTO_PATH];
    int nfolders = list_folders(folders);
    taglog("the whole card: %d folders", nfolders);
    while (is_play_mode() && !tagscan_stop && !ml_shutdown_requested)
    {
        msleep(500);
    }

    /* asked for in the menu: the file makes it go on after a restart */
    if (!is_file(TAGSCAN_ALL_FILE))
    {
        FILE *f = FIO_CreateFile(TAGSCAN_ALL_FILE);
        if (f)
        {
            FIO_CloseFile(f);
        }
    }

    keep_awake(1);
    worked = 1;
    tagscan_done = 0;
    memory_failures = 0;
    memset(&sum, 0, sizeof(sum));
    in_whole_card = 1;
    int start = get_ms_clock();
    for (int i = 0; i < nfolders && whole_card_goes_on(); i++)
    {
        do_folder(folders[i]);
    }
    in_whole_card = 0;
    log_sums("times", get_ms_clock() - start);
    keep_awake(0);

    int done = tagscan_done;
    int gave_up = memory_failures >= MAX_FAILURES;
    const char *problem = tagmodel_problem();
    const char *end = "done";
    if (ml_shutdown_requested)
    {
        end = "camera off, to be continued";
    }
    else if (tagscan_stop)
    {
        end = "stopped";
    }
    else if (gave_up)
    {
        end = "not enough memory, to be continued at the next start";
    }
    taglog("the whole card: %s, %d photos", end, done);
    if (!ml_shutdown_requested && !gave_up && !problem)
    {
        FIO_RemoveFile(TAGSCAN_ALL_FILE);
    }

    if (tagscan_stop)
    {
        /* that was done in the menu, which says so itself */
    }
    else if (problem)
    {
        tagbox_message(must_stop, "Photo tags: %s", problem);
    }
    else if (gave_up)
    {
        tagbox_message(must_stop,
                       "Photo tags: not enough memory, %d photos done", done);
    }
    else
    {
        tagbox_message(must_stop, "Photo tags: %d photos done", done);
    }
    tagscan_release();
    flush_log();
    return 1;
}
