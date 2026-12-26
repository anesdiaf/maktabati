#include "library/scan_job.h"

#include "app/log.h"
#include "storage/db.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

struct mkt_scan_job {
#ifdef _WIN32
    HANDLE thread;
    CRITICAL_SECTION lock;
#else
    void *thread;
#endif
    bool cancel;
    bool finished;
    mkt_error result;
    mkt_scan_report report;
    char db_path[1200];
    char root[1024];
};

#ifdef _WIN32

static void job_progress(void *user, const mkt_scan_report *report) {
    mkt_scan_job *job = user;
    EnterCriticalSection(&job->lock);
    job->report = *report;
    LeaveCriticalSection(&job->lock);
}

static bool job_cancelled(void *user) {
    mkt_scan_job *job = user;
    EnterCriticalSection(&job->lock);
    bool c = job->cancel;
    LeaveCriticalSection(&job->lock);
    return c;
}

static DWORD WINAPI job_thread(LPVOID arg) {
    mkt_scan_job *job = arg;
    mkt_scan_report report;
    memset(&report, 0, sizeof report);
    mkt_error result = MKT_ERR_IO;

    mkt_db db;
    if (mkt_db_open(&db, job->db_path) == MKT_OK) {
        mkt_scan_hooks hooks;
        hooks.progress = job_progress;
        hooks.cancelled = job_cancelled;
        hooks.user = job;
        result = mkt_scan_library(&db, job->root, &hooks, &report);
        mkt_db_close(&db);
    } else {
        MKT_LOG_ERROR("Scan worker cannot open database %s", job->db_path);
    }

    EnterCriticalSection(&job->lock);
    job->report = report;
    job->result = result;
    job->finished = true;
    LeaveCriticalSection(&job->lock);
    return 0;
}

mkt_scan_job *mkt_scan_job_start(const char *db_path, const char *root) {
    if (!db_path || !root || !db_path[0] || !root[0]) return NULL;
    mkt_scan_job *job = calloc(1, sizeof *job);
    if (!job) return NULL;
    snprintf(job->db_path, sizeof job->db_path, "%s", db_path);
    snprintf(job->root, sizeof job->root, "%s", root);
    InitializeCriticalSection(&job->lock);
    job->thread = CreateThread(NULL, 0, job_thread, job, 0, NULL);
    if (job->thread) SetThreadPriority(job->thread, THREAD_PRIORITY_BELOW_NORMAL);
    if (!job->thread) {
        DeleteCriticalSection(&job->lock);
        free(job);
        return NULL;
    }
    return job;
}

bool mkt_scan_job_running(mkt_scan_job *job) {
    if (!job) return false;
    EnterCriticalSection(&job->lock);
    bool running = !job->finished;
    LeaveCriticalSection(&job->lock);
    return running;
}

bool mkt_scan_job_snapshot(mkt_scan_job *job, mkt_scan_report *report,
                           bool *finished, mkt_error *result) {
    if (!job) return false;
    EnterCriticalSection(&job->lock);
    if (report) *report = job->report;
    if (finished) *finished = job->finished;
    if (result) *result = job->result;
    LeaveCriticalSection(&job->lock);
    return true;
}

void mkt_scan_job_cancel(mkt_scan_job *job) {
    if (!job) return;
    EnterCriticalSection(&job->lock);
    job->cancel = true;
    LeaveCriticalSection(&job->lock);
}

void mkt_scan_job_free(mkt_scan_job *job) {
    if (!job) return;
    if (job->thread) {
        WaitForSingleObject(job->thread, INFINITE);
        CloseHandle(job->thread);
    }
    DeleteCriticalSection(&job->lock);
    free(job);
}

#else /* !_WIN32 */

mkt_scan_job *mkt_scan_job_start(const char *db_path, const char *root) {
    (void)db_path;
    (void)root;
    return NULL;
}

bool mkt_scan_job_running(mkt_scan_job *job) {
    (void)job;
    return false;
}

bool mkt_scan_job_snapshot(mkt_scan_job *job, mkt_scan_report *report,
                           bool *finished, mkt_error *result) {
    (void)job;
    (void)report;
    (void)finished;
    (void)result;
    return false;
}

void mkt_scan_job_cancel(mkt_scan_job *job) { (void)job; }

void mkt_scan_job_free(mkt_scan_job *job) { free(job); }

#endif
