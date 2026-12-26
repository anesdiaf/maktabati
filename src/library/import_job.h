#ifndef MKT_LIBRARY_IMPORT_JOB_H
#define MKT_LIBRARY_IMPORT_JOB_H

#include "core/errors.h"
#include "library/importer.h"

#include <stdbool.h>
#include <stddef.h>

/* Progress of a background import of one or more files. */
typedef struct mkt_import_report {
    bool cancelled;
    size_t total;
    size_t done;
    size_t succeeded;
    size_t failed;
    size_t skipped;           /* files the user chose to skip on a name clash */
    char current[1024];       /* source path of the file being imported */
    mkt_error last_error;     /* error code of the most recent failure */
    char last_error_source[1024];
} mkt_import_report;

typedef struct mkt_import_job mkt_import_job;

/* Import the files on a background thread into dest_rel under root.
 * dest_rel is "" or NULL for the root folder. The paths are copied.
 * conflicts, when not NULL, holds one decision per path: keep both,
 * overwrite, or skip. NULL means keep both for every file. */
mkt_import_job *mkt_import_job_start(const char *root, const char *dest_rel,
                                     mkt_import_mode mode,
                                     const char *const *paths,
                                     const mkt_import_conflict *conflicts,
                                     size_t count);

/* Copy the latest progress and state. finished is true once the worker has
 * ended. Returns false when job is NULL. */
bool mkt_import_job_snapshot(mkt_import_job *job, mkt_import_report *report,
                             bool *finished);

/* Ask the worker to stop after the file it is copying now. */
void mkt_import_job_cancel(mkt_import_job *job);

/* Wait for the worker to end and free the job. */
void mkt_import_job_free(mkt_import_job *job);

#endif /* MKT_LIBRARY_IMPORT_JOB_H */
