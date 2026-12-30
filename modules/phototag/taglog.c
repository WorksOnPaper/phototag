/* SPDX-License-Identifier: GPL-2.0-or-later */
/* size matters here, not speed */
#pragma GCC optimize("Os")

#include <dryos.h>
#include <fio-ml.h>
#include <timer.h>
#include "taglog.h"

#define LOG_FILE "ML/LOGS/PHOTOTAG.LOG"
#define LOG_FILE_OLD "ML/LOGS/PHOTOTAG.OLD"
#define LOG_FILE_MAX 40000

static char kept[1500];
static int kept_len = 0;

/* the camera is being switched off: nothing goes to the card any more */
static int closed = 0;

/* our task writes lines, and so does the one that switches the camera off */
static struct semaphore *log_sem = 0;

void taglog_init()
{
    log_sem = create_named_semaphore("phototag_log", SEM_CREATE_UNLOCKED);
}

/* with log_sem taken */
static void write_kept()
{
    uint32_t size = 0;
    if (!kept_len || closed)
    {
        return;
    }
    /* start a new file when this one is long, and keep one old one */
    if (!FIO_GetFileSize(LOG_FILE, &size) && size > LOG_FILE_MAX)
    {
        FIO_RemoveFile(LOG_FILE_OLD);
        FIO_RenameFile(LOG_FILE, LOG_FILE_OLD);
    }
    FILE *f = FIO_CreateFileOrAppend(LOG_FILE);
    if (f)
    {
        FIO_WriteFile(f, kept, kept_len);
        FIO_CloseFile(f);
    }
    kept_len = 0;
}

void taglog_flush()
{
    take_semaphore(log_sem, 0);
    write_kept();
    give_semaphore(log_sem);
}

void taglog_close()
{
    /* Canon waits for us now, so not for ever */
    if (take_semaphore(log_sem, 1000))
    {
        return;
    }
    write_kept();
    closed = 1;
    give_semaphore(log_sem);
}

void taglog(const char *fmt, ...)
{
    char line[320];
    va_list args;
    int len = snprintf(line, sizeof(line), "%7d  ", get_ms_clock());
    va_start(args, fmt);
    len += vsnprintf(line + len, sizeof(line) - len - 2, fmt, args);
    va_end(args);
    len = MIN(len, (int) sizeof(line) - 2);
    line[len++] = '\n';
    take_semaphore(log_sem, 0);
    if (kept_len + len > (int) sizeof(kept))
    {
        write_kept();
    }
    if (!closed)
    {
        memcpy(kept + kept_len, line, len);
        kept_len += len;
    }
    give_semaphore(log_sem);
}
