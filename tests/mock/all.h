#pragma once
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <setjmp.h>
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define COUNT(x) (int) (sizeof(x) / sizeof(x[0]))
#define CONFIG_INT(n, v, d) int v = d
#define O_SYNC 0
#define O_RDONLY 0
#define tmp_malloc malloc
#define tmp_free free
#define fio_malloc malloc
#define fio_free free
#define ATTR_DIRECTORY 0x10
#define IS_ERROR(d) (!(d))
#define TASK_LOOP while (1)
#define MENU_SELECT_FUNC(f) void f(void *priv, int delta)
#define MENU_UPDATE_FUNC(f) void f(void *e, void *i)
#define MENU_SET_VALUE(...)
#define MENU_SET_WARNING(...)
#define MENU_EOL  \
    {             \
        .name = 0 \
    }
#define DEP_PHOTO_MODE 0
#define MODULE_INFO_START()
#define MODULE_INFO_END()
#define MODULE_INIT(x)
#define MODULE_DEINIT(x)
#define MODULE_CONFIGS_START()
#define MODULE_CONFIGS_END()
#define MODULE_CONFIG(x)

struct menu_entry
{
    const char *name;
    void *priv;
    int min, max, depends_on;
    void *update, *select;
    const char *help, *help2;
    struct menu_entry *children;
};

struct file_info
{
    uint32_t mode, size;
    char name[64];
};

struct fio_file
{
    struct file_info i;
};

struct fio_dirent
{
    DIR *d;
    char p[200];
};

struct card
{
    int file_number;
};
extern struct card card;
extern int lv, ml_shutdown_requested, half;
extern const char *camera_model;

static struct card *get_shooting_card()
{
    return &card;
}

int get_ms_clock();
void msleep(int);

static int get_halfshutter_pressed()
{
    return half;
}

static int is_movie_mode()
{
    return 0;
}

extern int menu_shown;

static int gui_menu_shown()
{
    return menu_shown;
}

struct semaphore
{
    int taken;
};

#define SEM_CREATE_UNLOCKED 1

static struct semaphore *create_named_semaphore(const char *name, int unlocked)
{
    static struct semaphore sem;
    return &sem;
}

/* there is one task here: to wait would be for ever */
static int take_semaphore(struct semaphore *sem, int timeout)
{
    assert(sem && !sem->taken);
    sem->taken = 1;
    return 0;
}

static int give_semaphore(struct semaphore *sem)
{
    assert(sem->taken);
    sem->taken = 0;
    return 0;
}

static void gui_stop_menu()
{
    menu_shown = 0;
}

static const char *P(const char *p)
{
    static char b[8][300];
    static int k;
    k = (k + 1) & 7;
    snprintf(b[k], 300, "%s/%s", getenv("SD"), p[1] == ':' ? p + 3 : p);
    return b[k];
}

/* these stand in for Magic Lantern on the PC. SD is the folder that plays the
 * card */
static int FIO_GetFileSize(const char *p, uint32_t *n)
{
    struct stat s;
    if (stat(P(p), &s))
    {
        return -1;
    }
    *n = s.st_size;
    return 0;
}

static FILE *FIO_CreateFileOrAppend(const char *p)
{
    return fopen(P(p), "ab");
}

static FILE *FIO_CreateFile(const char *p)
{
    return fopen(P(p), "wb");
}

static FILE *FIO_OpenFile(const char *p, int m)
{
    return fopen(P(p), "rb");
}

static int is_file(const char *p)
{
    uint32_t n;
    return !FIO_GetFileSize(p, &n);
}

static int FIO_WriteFile(FILE *f, const void *b, int n)
{
    return fwrite(b, 1, n, f);
}

static int FIO_ReadFile(FILE *f, void *b, int n)
{
    return fread(b, 1, n, f);
}

static void FIO_CloseFile(FILE *f)
{
    fclose(f);
}

static int FIO_SeekSkipFile(FILE *f, int o, int w)
{
    fseek(f, o, w);
    return ftell(f);
}

static int FIO_RemoveFile(const char *p)
{
    return unlink(P(p));
}

static void FIO_CreateDirectory(const char *p)
{
    mkdir(P(p), 0755);
}

static uint8_t *read_entire_file(const char *p, int *n)
{
    FILE *f = fopen(P(p), "rb");
    if (!f)
    {
        return 0;
    }
    fseek(f, 0, 2);
    *n = ftell(f);
    rewind(f);
    uint8_t *b = malloc(*n);
    if (fread(b, 1, *n, f))
    {
    }
    fclose(f);
    return b;
}

static struct fio_file *alloc_fio_file()
{
    return calloc(1, sizeof(struct fio_file));
}

static struct file_info convert_fio_file_info(struct fio_file *f)
{
    return f->i;
}

static int FIO_FindNextEx(struct fio_dirent *d, struct fio_file *f)
{
    struct dirent *e = readdir(d->d);
    if (!e)
    {
        return -1;
    }
    char q[600];
    snprintf(q, 600, "%s/%s", d->p, e->d_name);
    struct stat s;
    stat(q, &s);
    snprintf(f->i.name, 64, "%s", e->d_name);
    f->i.mode = S_ISDIR(s.st_mode) ? ATTR_DIRECTORY : 0;
    f->i.size = s.st_size;
    return 0;
}

static struct fio_dirent *FIO_FindFirstEx(const char *p, struct fio_file *f)
{
    struct fio_dirent *d = calloc(1, sizeof *d);
    snprintf(d->p, 200, "%s", P(p));
    d->d = opendir(d->p);
    if (!d->d)
    {
        return 0;
    }
    FIO_FindNextEx(d, f);
    return d;
}

static void FIO_FindClose(struct fio_dirent *d)
{
    closedir(d->d);
    free(d);
}

static const char *get_dcim_dir()
{
    return "B:/DCIM/100CANON";
}

static const char *get_file_prefix()
{
    return "IMG_";
}

static void NotifyBox(int t, const char *f, ...)
{
    va_list a;
    va_start(a, f);
    printf("  [screen] ");
    vprintf(f, a);
    puts("");
    va_end(a);
}

extern int kept_awake;

static void powersave_prohibit()
{
    kept_awake = 1;
}

static void powersave_permit()
{
    kept_awake = 0;
}

static void menu_add(const char *a, void *b, int n)
{
}

static void task_create(const char *a, int b, int c, void *d, int e)
{
}

/* the drawing layer */
#define COLOR_EMPTY 0
#define COLOR_BLACK 2
#define COLOR_WHITE 1
#define FONT_LARGE 0
#define FONT_MED_LARGE 1
#define FONT(a, b, c) 0
#define LAYER_PIXELS(i) layer_px
static uint32_t layer_px[960 * 540];
static uint8_t ml_px[960 * 540];
static int ml_dirty;
static int bmp_string_width(int f, const char *s)
{
    return strlen(s) * (f ? 13 : 15);
}
static void bmp_fill(int c, int x, int y, int w, int h)
{
    for (int i = 0; i < h; i++)
    {
        memset(ml_px + (30 + y + i) * 960 + 120 + x, c, w);
    }
    ml_dirty = 1;
}
static void bmp_printf(int f, int x, int y, const char *t, const char *s)
{
    printf("  [message] %s\n", s);
    for (int i = 0; i < 32; i++)
    {
        for (int k = 0; k < (int) strlen(s) * 13; k += 3)
        {
            ml_px[(30 + y + i) * 960 + 120 + x + k] = 1;
        }
    }
    ml_dirty = 1;
}
static int shown;

static uint8_t *bmp_vram()
{
    return ml_px + 30 * 960 + 120;
}

static void ml_refresh()
{
    if (ml_dirty)
    {
        shown++;
        for (int i = 0; i < 960 * 540; i++)
        {
            if (ml_px[i])
            {
                layer_px[i] = ml_px[i] == 1 ? 0xffebebeb : 0xff000000;
            }
        }
        ml_dirty = 0;
    }
}

#define streq(a, b) (!strcmp(a, b))

static int FIO_RenameFile(const char *a, const char *b)
{
    char x[300];
    strcpy(x, P(a));
    return rename(x, P(b));
}

#ifndef ABS
#define ABS(a) ((a) < 0 ? -(a) : (a))
#endif
int GetFreeMemForMalloc()
{
    return 390000;
}

int GetFreeMemForAllocateMemory()
{
    return 1600000;
}

int is_pure_play_movie_mode()
{
    return 0;
}
