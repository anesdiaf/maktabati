#ifndef MKT_LIBRARY_SCANNER_H
#define MKT_LIBRARY_SCANNER_H

#include "core/errors.h"
#include "storage/db.h"

#include <stdbool.h>
#include <stddef.h>

/* Result and progress of one library scan. Plain data: the worker fills it
 * and the UI copies it under a lock. */
typedef struct mkt_scan_report {
    bool cancelled;
    size_t revision;      /* incremented when a batch is committed */
    size_t files_found;   /* supported book files seen so far */
    size_t books_added;
    size_t books_updated;
    size_t books_unchanged;
    size_t books_missing; /* records marked missing at the end of the scan */
    size_t metadata_read; /* files whose metadata was read (new, changed, or unchecked) */
    size_t errors;
    char current[1024];   /* relative path of the item being handled */
    char last_error[512];
} mkt_scan_report;

/* Optional hooks, called on the scanning thread. */
typedef struct mkt_scan_hooks {
    void (*progress)(void *user, const mkt_scan_report *report);
    bool (*cancelled)(void *user);
    void *user;
} mkt_scan_hooks;

/* Scan mode: discover only inserts/updates rows; enrich only reads metadata
 * and covers for rows that still need them. */
typedef enum mkt_scan_mode {
    MKT_SCAN_MODE_DISCOVER = 0,
    MKT_SCAN_MODE_ENRICH = 1
} mkt_scan_mode;

/* Fast discovery pass: walk the library and insert or update book rows.
 * No metadata is read and no covers are generated. Missing files are marked
 * (unless cancelled). Categories are refreshed from the folders first. */
mkt_error mkt_scan_discover(mkt_db *db, const char *root, const mkt_scan_hooks *hooks,
                            mkt_scan_report *out);

/* Enrichment pass: read metadata and generate/extract covers for rows that
 * still need them. Assumes discovery has run. Does not walk for missing files. */
mkt_error mkt_scan_enrich(mkt_db *db, const char *root, const mkt_scan_hooks *hooks,
                          mkt_scan_report *out);

/* Full scan: discovery followed by enrichment, in one call. */
mkt_error mkt_scan_library(mkt_db *db, const char *root, const mkt_scan_hooks *hooks,
                           mkt_scan_report *out);

#endif /* MKT_LIBRARY_SCANNER_H */
