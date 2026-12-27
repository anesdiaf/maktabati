#ifndef MKT_STORAGE_REPO_BOOKS_H
#define MKT_STORAGE_REPO_BOOKS_H

#include "storage/db.h"

#include <stdbool.h>
#include <stddef.h>

/* Minimal book state the scanner needs to compare a file with its record. */
typedef struct mkt_book_scan_row {
    long long id;
    long long category_id; /* 0 when uncategorized (NULL in the table) */
    long long file_size;
    long long mtime_ns;
    bool missing;
    bool hidden; /* removed from the library; the scanner ignores the file */
    bool metadata_checked; /* metadata_checked_at is set */
    bool has_cover;        /* cover_path is set */
    char cover_kind[16];   /* extracted, generated, custom, or "" */
    char content_hash[64];  /* content hash; empty when unknown */
    char rel_path_key[1024];
} mkt_book_scan_row;

typedef struct mkt_book_scan_rows {
    mkt_book_scan_row *items;
    size_t count;
    size_t cap;
} mkt_book_scan_rows;

void mkt_book_scan_rows_free(mkt_book_scan_rows *rows);

/* Load all book rows for an incremental scan. */
mkt_error mkt_repo_books_load_scan_rows(mkt_db *db, mkt_book_scan_rows *out);

typedef struct mkt_book_new {
    long long category_id; /* 0 for uncategorized */
    const char *filename;
    const char *rel_path;
    const char *rel_path_key;
    const char *format;
    long long file_size;
    long long mtime_ns;
} mkt_book_new;

/* Insert a newly discovered book. */
mkt_error mkt_repo_books_insert_scan(mkt_db *db, const mkt_book_new *book, long long *id_out);

/* Update the path-level fields after a file changed on disk. Clears missing_at. */
mkt_error mkt_repo_books_update_scan(mkt_db *db, long long id, long long category_id,
                                     long long file_size, long long mtime_ns);

/* Set missing_at when it is still NULL. Keeps the first missing time. */
mkt_error mkt_repo_books_mark_missing(mkt_db *db, long long id);

/* Insert one scan error row. rel_path may be "" when not known. */
mkt_error mkt_repo_scan_error_add(mkt_db *db, const char *rel_path, const char *message);

/* Remove errors from a previous scan. */
mkt_error mkt_repo_scan_errors_clear(mkt_db *db);

typedef struct mkt_scan_error_item {
    char rel_path[1024];
    char message[512];
} mkt_scan_error_item;

typedef struct mkt_scan_error_list {
    mkt_scan_error_item *items;
    size_t count;
    size_t cap;
} mkt_scan_error_list;

void mkt_scan_error_list_free(mkt_scan_error_list *list);

/* Read every row from scan_errors, in insertion order. */
mkt_error mkt_repo_scan_errors_list(mkt_db *db, mkt_scan_error_list *out);

/* Move a book record to a new folder and path after the file moved on disk.
 * Keeps the same row id, so metadata and notes stay linked. Clears missing_at. */
mkt_error mkt_repo_books_move_path(mkt_db *db, long long id, long long category_id,
                                   const char *filename, const char *rel_path,
                                   const char *rel_path_key);

/* Hide a book from the library without touching its file. */
mkt_error mkt_repo_books_hide(mkt_db *db, long long id);

/* Delete a book record. Never touches the file on disk. */
mkt_error mkt_repo_books_delete(mkt_db *db, long long id);

/* Delete any book record with this path key, except keep_id (pass 0 to
 * delete all matches). Used when an overwrite replaces an existing file. */
mkt_error mkt_repo_books_delete_other_by_key(mkt_db *db, const char *rel_path_key,
                                             long long keep_id);

/* Document metadata values extracted for one book (T09). Empty strings and
 * 0 mean "missing". The storage layer stores them as NULL. */
typedef struct mkt_book_metadata_values {
    const char *title;
    const char *language;
    const char *identifiers;
    const char *description;
    const char *raw_metadata;
    int pub_year; /* 0 = missing */
    int page_count; /* 0 = missing */
    const char *publisher;
    const char *const *authors;
    size_t author_count;
} mkt_book_metadata_values;

/* Store extracted document metadata for a book and mark it checked.
 * A title with source 'user' is never overwritten. Authors replace the old
 * document authors. Missing values are stored as NULL. */
mkt_error mkt_repo_books_set_metadata(mkt_db *db, long long id,
                                      const mkt_book_metadata_values *values);

/* Mark a book as checked without changing its metadata (for unreadable or
 * empty documents). Prevents repeated extraction on unchanged files. */
mkt_error mkt_repo_books_mark_metadata_checked(mkt_db *db, long long id);

/* One row for library views (dashboard counts and kanban cards). */
typedef struct mkt_book_list_item {
    long long id;
    long long category_id; /* 0 when the book is directly in the library root */
    char filename[256];
    char rel_path[1024];
    char format[16];
    bool missing;
    char title[256];      /* app/document title; empty when none */
    char author[256];     /* first author; empty when none */
    char publisher[256];  /* publisher name; empty when none */
    int pub_year;         /* 0 when none */
    char added_at[32];    /* ISO timestamp stored by SQLite */
    char cover_path[260]; /* relative to the app data folder; empty when none */
    char cover_kind[16];  /* extracted, generated, custom, or "" */
    char content_hash[64]; /* content hash; empty when unknown */
} mkt_book_list_item;

typedef struct mkt_book_list {
    mkt_book_list_item *items;
    size_t count;
    size_t cap;
} mkt_book_list;

void mkt_book_list_free(mkt_book_list *list);

/* Load all visible books (hidden ones are left out) ordered by file name. */
mkt_error mkt_repo_books_list_all(mkt_db *db, mkt_book_list *out);

/* Store the cached cover location and kind for a book. NULL or "" clears it.
 * kind must be "extracted", "generated" or "custom" (NULL clears it too). */
mkt_error mkt_repo_books_set_cover(mkt_db *db, long long id, const char *cover_path,
                                   const char *cover_kind);

/* Store a content hash for a book. NULL or "" clears it. */
mkt_error mkt_repo_books_set_content_hash(mkt_db *db, long long id, const char *hash);

/* Load books whose content_hash appears more than once. */
mkt_error mkt_repo_books_list_duplicates(mkt_db *db, mkt_book_list *out);

/* Load the cached cover location and kind. Empty strings when none. */
mkt_error mkt_repo_books_get_cover(mkt_db *db, long long id, char *cover_path,
                                   size_t cover_path_cap, char *cover_kind,
                                   size_t cover_kind_cap);

/* Load the title and first author for cover generation. Empty when none. */
mkt_error mkt_repo_books_get_cover_text(mkt_db *db, long long id, char *title,
                                        size_t title_cap, char *author,
                                        size_t author_cap);

/* Which metadata fields the user edited in this app. A set bit preserves the
 * app-only value when a rescan reads metadata from the document again, and
 * marks the field's source as "Edited in app" in the details view. */
typedef enum mkt_book_field {
    MKT_BOOK_FIELD_TITLE = 1u << 0,
    MKT_BOOK_FIELD_AUTHORS = 1u << 1,
    MKT_BOOK_FIELD_PUBLISHER = 1u << 2,
    MKT_BOOK_FIELD_YEAR = 1u << 3,
    MKT_BOOK_FIELD_COUNTRY = 1u << 4,
    MKT_BOOK_FIELD_LANGUAGE = 1u << 5,
    MKT_BOOK_FIELD_IDENTIFIERS = 1u << 6,
    MKT_BOOK_FIELD_DESCRIPTION = 1u << 7
} mkt_book_field;

/* App-only metadata edits for one book. Empty strings clear a field; authors
 * is a comma-separated list of names. Values are trimmed. Only fields whose
 * value changes are marked as user-edited, so untouched fields keep following
 * document metadata. Source documents are never modified. */
typedef struct mkt_book_metadata_edit {
    const char *title;
    const char *authors;
    const char *publisher;
    int pub_year; /* 0 clears the year; valid range is 1..9999 when set */
    const char *country;
    const char *language;
    const char *identifiers;
    const char *description;
} mkt_book_metadata_edit;

/* Save app-only metadata edits for one book. Existing authors and publishers
 * with the same name (case-insensitive) are reused; new names are created.
 * Returns MKT_ERR_NOT_FOUND when the book does not exist, MKT_ERR_IO for
 * invalid input or a database failure; the book's metadata is unchanged on
 * failure. */
mkt_error mkt_repo_books_update_app_metadata(mkt_db *db, long long id,
                                             const mkt_book_metadata_edit *edit);

/* Full book record for the details dialog. Empty strings and 0 mean the value
 * is missing. authors is owned by the caller; free it with
 * mkt_book_details_free. user_fields holds mkt_book_field bits. */
typedef struct mkt_book_details {
    long long id;
    long long category_id; /* 0 when uncategorized */
    char filename[256];
    char rel_path[1024];
    char format[16];
    long long file_size;
    bool missing;
    char title[256];
    char title_source[16]; /* document, user, filename, or "" */
    char publisher[256];
    int pub_year; /* 0 = missing */
    int page_count; /* 0 = missing */
    char country[128];
    char language[64];
    char identifiers[512];
    char description[2048];
    char cover_path[260];
    char cover_kind[16];
    char added_at[64];
    unsigned user_fields; /* mkt_book_field bits edited in the app */
    char **authors;
    size_t author_count;
} mkt_book_details;

/* Release the author list and clear the struct. */
void mkt_book_details_free(mkt_book_details *details);

/* Load all stored details for one book. Returns MKT_ERR_NOT_FOUND when the id
 * does not exist. */
mkt_error mkt_repo_books_get_details(mkt_db *db, long long id, mkt_book_details *out);

/* Point a missing book record at a new relative path inside the library root.
 * Clears the missing flag. Returns MKT_ERR_IO on failure. */
mkt_error mkt_repo_books_relink(mkt_db *db, long long id, const char *rel_path);

#endif /* MKT_STORAGE_REPO_BOOKS_H */
