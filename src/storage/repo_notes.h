#ifndef MKT_STORAGE_REPO_NOTES_H
#define MKT_STORAGE_REPO_NOTES_H

#include "storage/db.h"

#include <stddef.h>

typedef struct mkt_note {
    long long id;
    long long book_id;
    char title[256];
    char body[4096];
    int page;
    char chapter[256];
    char position_label[256];
    char created_at[32];
    char updated_at[32];
} mkt_note;

typedef struct mkt_note_list {
    mkt_note *items;
    size_t count;
    size_t cap;
} mkt_note_list;

void mkt_note_list_free(mkt_note_list *list);

/* All notes for one book, newest first. */
mkt_error mkt_repo_notes_list(mkt_db *db, long long book_id, mkt_note_list *out);

/* Create a note and return its id. */
mkt_error mkt_repo_notes_create(mkt_db *db, long long book_id, const char *title,
                                const char *body, int page, const char *chapter,
                                const char *position_label, long long *id_out);

/* Update an existing note. */
mkt_error mkt_repo_notes_update(mkt_db *db, long long id, const char *title,
                                const char *body, int page, const char *chapter,
                                const char *position_label);

/* Delete a note by id. */
mkt_error mkt_repo_notes_delete(mkt_db *db, long long id);

#endif /* MKT_STORAGE_REPO_NOTES_H */
