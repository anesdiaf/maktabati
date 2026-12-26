#ifndef MKT_LIBRARY_SCAN_JOB_H
#define MKT_LIBRARY_SCAN_JOB_H

#include "core/errors.h"
#include "library/scanner.h"

#include <stdbool.h>

/* One background library scan. The worker thread opens its own SQLite
 * connection to db_path, runs the scan, and reports through locked plain
 * data. The UI thread polls a snapshot each frame. */
typedef struct mkt_scan_job mkt_scan_job;

/* Start a scan in a background thread. Returns NULL when the thread cannot
 * start. db_path is the database file the UI uses. */
mkt_scan_job *mkt_scan_job_start(const char *db_path, const char *root);

/* True while the worker thread has not finished yet. */
bool mkt_scan_job_running(mkt_scan_job *job);

/* Copy the latest report and state. finished is true once the worker has
 * ended; result is the return value of the scan in that case. Returns false
 * when job is NULL. */
bool mkt_scan_job_snapshot(mkt_scan_job *job, mkt_scan_report *report,
                           bool *finished, mkt_error *result);

/* Ask the worker to stop soon. The scan keeps what it found so far. */
void mkt_scan_job_cancel(mkt_scan_job *job);

/* Wait for the worker to end and free the job. Cancel first when the caller
 * does not want to wait for a full scan. */
void mkt_scan_job_free(mkt_scan_job *job);

#endif /* MKT_LIBRARY_SCAN_JOB_H */
