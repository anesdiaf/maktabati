#include "library/import_job.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

struct mkt_import_job {
#ifdef _WIN32
    HANDLE thread;
    CRITICAL_SECTION lock;
#else
    void *thread;
#endif
    bool cancel;
    bool finished;
    mkt_import_report report;
    char root[1024];
    char dest_rel[1024];
    mkt_import_mode mode;
    char **paths;
    mkt_import_conflict *conflicts;
    size_t count;
};

#ifdef _WIN32

static void free_paths(mkt_import_job *job) {
    for (size_t i = 0; i < job->count; i++) free(job->paths[i]);
    free(job->paths);
    free(job->conflicts);
    job->paths = NULL;
    job->conflicts = NULL;
    job->count = 0;
}

static DWORD WINAPI job_thread(LPVOID arg) {
    mkt_import_job *job = arg;
    for (size_t i = 0; i < job->count; i++) {
        EnterCriticalSection(&job->lock);
        bool cancel = job->cancel;
        snprintf(job->report.current, sizeof job->report.current, "%s", job->paths[i]);
        LeaveCriticalSection(&job->lock);
        if (cancel) {
            EnterCriticalSection(&job->lock);
            job->report.cancelled = true;
            LeaveCriticalSection(&job->lock);
            break;
        }

        mkt_import_conflict conflict = job->conflicts[i];
        if (conflict == MKT_IMPORT_SKIP) {
            EnterCriticalSection(&job->lock);
            job->report.done++;
            job->report.skipped++;
            LeaveCriticalSection(&job->lock);
            continue;
        }
        mkt_import_result result;
        mkt_error err = mkt_import_file(job->root, job->dest_rel,
                                        job->paths[i], job->mode, conflict, &result);

        EnterCriticalSection(&job->lock);
        job->report.done++;
        if (err == MKT_OK) {
            job->report.succeeded++;
        } else {
            job->report.failed++;
            job->report.last_error = err;
            snprintf(job->report.last_error_source, sizeof job->report.last_error_source,
                     "%s", job->paths[i]);
        }
        LeaveCriticalSection(&job->lock);
    }
    EnterCriticalSection(&job->lock);
    job->finished = true;
    LeaveCriticalSection(&job->lock);
    return 0;
}

mkt_import_job *mkt_import_job_start(const char *root, const char *dest_rel,
                                     mkt_import_mode mode,
                                     const char *const *paths,
                                     const mkt_import_conflict *conflicts,
                                     size_t count) {
    if (!root || !paths || count == 0) return NULL;
    mkt_import_job *job = calloc(1, sizeof *job);
    if (!job) return NULL;
    snprintf(job->root, sizeof job->root, "%s", root);
    if (dest_rel) snprintf(job->dest_rel, sizeof job->dest_rel, "%s", dest_rel);
    job->mode = mode;
    job->count = count;
    job->paths = calloc(count, sizeof *job->paths);
    job->conflicts = calloc(count, sizeof *job->conflicts);
    if (!job->paths || !job->conflicts) {
        free_paths(job);
        free(job);
        return NULL;
    }
    bool ok = true;
    for (size_t i = 0; i < count; i++) {
        job->paths[i] = malloc(strlen(paths[i]) + 1);
        if (!job->paths[i]) { ok = false; break; }
        strcpy(job->paths[i], paths[i]);
        job->conflicts[i] = conflicts ? conflicts[i] : MKT_IMPORT_KEEP_BOTH;
    }
    if (!ok) {
        free_paths(job);
        free(job);
        return NULL;
    }
    job->report.total = count;
    InitializeCriticalSection(&job->lock);
    job->thread = CreateThread(NULL, 0, job_thread, job, 0, NULL);
    if (!job->thread) {
        DeleteCriticalSection(&job->lock);
        free_paths(job);
        free(job);
        return NULL;
    }
    return job;
}

bool mkt_import_job_snapshot(mkt_import_job *job, mkt_import_report *report,
                             bool *finished) {
    if (!job) return false;
    EnterCriticalSection(&job->lock);
    if (report) *report = job->report;
    if (finished) *finished = job->finished;
    LeaveCriticalSection(&job->lock);
    return true;
}

void mkt_import_job_cancel(mkt_import_job *job) {
    if (!job) return;
    EnterCriticalSection(&job->lock);
    job->cancel = true;
    LeaveCriticalSection(&job->lock);
}

void mkt_import_job_free(mkt_import_job *job) {
    if (!job) return;
    if (job->thread) {
        WaitForSingleObject(job->thread, INFINITE);
        CloseHandle(job->thread);
    }
    DeleteCriticalSection(&job->lock);
    free_paths(job);
    free(job);
}

#else /* !_WIN32 */

mkt_import_job *mkt_import_job_start(const char *root, const char *dest_rel,
                                     mkt_import_mode mode,
                                     const char *const *paths,
                                     const mkt_import_conflict *conflicts,
                                     size_t count) {
    (void)root;
    (void)dest_rel;
    (void)mode;
    (void)paths;
    (void)conflicts;
    (void)count;
    return NULL;
}

bool mkt_import_job_snapshot(mkt_import_job *job, mkt_import_report *report,
                             bool *finished) {
    (void)job;
    (void)report;
    (void)finished;
    return false;
}

void mkt_import_job_cancel(mkt_import_job *job) { (void)job; }

void mkt_import_job_free(mkt_import_job *job) { free(job); }

#endif
