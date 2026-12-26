#ifndef MKT_STORAGE_REPO_READING_H
#define MKT_STORAGE_REPO_READING_H

#include "storage/db.h"
#include "search/search.h"

#include <stddef.h>

typedef struct mkt_reading_list {
    long long id;
    char name[256];
    char name_key[512];
    char description[1024];
} mkt_reading_list;

typedef struct mkt_reading_list_list {
    mkt_reading_list *items;
    size_t count;
    size_t cap;
} mkt_reading_list_list;

void mkt_reading_list_list_free(mkt_reading_list_list *list);

/* All reading lists ordered by name (case-insensitive). */
mkt_error mkt_repo_reading_lists_list(mkt_db *db, mkt_reading_list_list *out);

/* Find one reading list by id. Returns MKT_ERR_NOT_FOUND when missing. */
mkt_error mkt_repo_reading_lists_find(mkt_db *db, long long id, mkt_reading_list *out);

/* Find one reading list by name (case-insensitive). Returns MKT_ERR_NOT_FOUND when missing. */
mkt_error mkt_repo_reading_lists_find_by_name(mkt_db *db, const char *name, mkt_reading_list *out);

/* Create the reading list if missing, or reuse the existing one with the same
 * case-insensitive name. Returns the reading list id in *id_out. */
mkt_error mkt_repo_reading_lists_get_or_create(mkt_db *db, const char *name,
                                              const char *description, long long *id_out);

/* Rename a reading list. Returns MKT_ERR_IO when the new name is empty or already
 * used by another reading list (case-insensitive). */
mkt_error mkt_repo_reading_lists_rename(mkt_db *db, long long id, const char *new_name);

/* Delete a reading list by id. Cascades to reading_list_books. */
mkt_error mkt_repo_reading_lists_delete(mkt_db *db, long long id);

/* Assign a book to a reading list. Duplicate assignment is ignored. */
mkt_error mkt_repo_reading_lists_assign(mkt_db *db, long long book_id, long long list_id,
                                       int position, int priority);

/* Remove a book from a reading list. Missing assignment is ignored. */
mkt_error mkt_repo_reading_lists_unassign(mkt_db *db, long long book_id, long long list_id);

/* List the reading lists assigned to one book, ordered by name. */
mkt_error mkt_repo_reading_lists_for_book(mkt_db *db, long long book_id,
                                         mkt_reading_list_list *out);

/* List the book ids assigned to one reading list. Caller frees *ids_out. */
mkt_error mkt_repo_reading_lists_book_ids(mkt_db *db, long long list_id,
                                         long long **ids_out, size_t *count_out);

/* Set or clear the reading status for a book. status is mkt_reading_status_filter.
 * MKT_READING_STATUS_UNSET (or ANY) clears the status row's status value. */
mkt_error mkt_repo_reading_status_set(mkt_db *db, long long book_id, int status);

/* Read the current reading status for a book (MKT_READING_STATUS_UNSET if none). */
mkt_error mkt_repo_reading_status_get(mkt_db *db, long long book_id, int *status_out);

/* Progress record for one book. Empty strings and 0 mean "not set". */
typedef struct mkt_reading_progress {
    int status; /* mkt_reading_status_filter; ANY keeps the existing status */
    char position_kind[16]; /* page, chapter, percent, or empty */
    int page;
    int total_pages;
    char chapter[256];
    double percent;
    char started_at[32];
    char last_read_at[32];
    char completed_at[32];
    bool has_row;
} mkt_reading_progress;

/* Load the progress record for one book. Returns MKT_OK even when no row exists;
 * has_row is false in that case. */
mkt_error mkt_repo_reading_progress_get(mkt_db *db, long long book_id,
                                        mkt_reading_progress *out);

/* Create or update the progress record. status ANY keeps the stored status;
 * empty position_kind/page/percent clear those fields. Timestamps are managed
 * by storage. */
mkt_error mkt_repo_reading_progress_update(mkt_db *db, long long book_id,
                                           const mkt_reading_progress *in);

/* Mark a book complete: set status completed, percent 100, and completed_at. */
mkt_error mkt_repo_reading_progress_mark_complete(mkt_db *db, long long book_id);

#endif /* MKT_STORAGE_REPO_READING_H */
