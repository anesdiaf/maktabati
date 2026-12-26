#include "app/log.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static SRWLOCK g_log_lock = SRWLOCK_INIT;
static void log_lock(void) { AcquireSRWLockExclusive(&g_log_lock); }
static void log_unlock(void) { ReleaseSRWLockExclusive(&g_log_lock); }
#else
static void log_lock(void) {}
static void log_unlock(void) {}
#endif

static FILE *g_log_file = NULL;

bool mkt_log_open(const char *path) {
    if (!path || path[0] == '\0') return false;
    log_lock();
    if (g_log_file) {
        fclose(g_log_file);
        g_log_file = NULL;
    }

    /* Simple rotation: keep one previous file. */
    FILE *probe = fopen(path, "rb");
    if (probe) {
        fseek(probe, 0, SEEK_END);
        long size = ftell(probe);
        fclose(probe);
        if (size > 1024L * 1024L) {
            char old_path[1400];
            if (snprintf(old_path, sizeof old_path, "%s.old", path) < (int)sizeof old_path) {
                remove(old_path);
                rename(path, old_path);
            }
        }
    }

    g_log_file = fopen(path, "ab");
    bool ok = g_log_file != NULL;
    log_unlock();
    return ok;
}

void mkt_log_close(void) {
    log_lock();
    if (g_log_file) {
        fclose(g_log_file);
        g_log_file = NULL;
    }
    log_unlock();
}

void mkt_log_write(mkt_log_level level, const char *fmt, ...) {
    const char *name = "INFO";
    if (level == MKT_LOG_WARN) name = "WARN";
    else if (level == MKT_LOG_ERROR) name = "ERROR";

    char message[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(message, sizeof message, fmt, args);
    va_end(args);

    time_t now = time(NULL);
    struct tm *tm_now = localtime(&now);
    char stamp[32] = "0000-00-00 00:00:00";
    if (tm_now) {
        strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", tm_now);
    }

    log_lock();
    if (g_log_file) {
        fprintf(g_log_file, "%s [%s] %s\n", stamp, name, message);
        fflush(g_log_file);
    }
    log_unlock();
}
