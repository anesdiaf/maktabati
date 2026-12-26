#ifndef MKT_STORAGE_REPO_TAGS_H
#define MKT_STORAGE_REPO_TAGS_H

#include "storage/db.h"

#include <stddef.h>

typedef struct mkt_tag {
    long long id;
    char name[256];
    char name_key[512];
} mkt_tag;

typedef struct mkt_tag_list {
    mkt_tag *items;
    size_t count;
    size_t cap;
} mkt_tag_list;

void mkt_tag_list_free(mkt_tag_list *list);

/* All tags ordered by name (case-insensitive). */
mkt_error mkt_repo_tags_list(mkt_db *db, mkt_tag_list *out);

/* Find one tag by id. Returns MKT_ERR_NOT_FOUND when missing. */
mkt_error mkt_repo_tags_find(mkt_db *db, long long id, mkt_tag *out);

/* Find one tag by name (case-insensitive). Returns MKT_ERR_NOT_FOUND when missing. */
mkt_error mkt_repo_tags_find_by_name(mkt_db *db, const char *name, mkt_tag *out);

/* Create the tag if missing, or reuse the existing one with the same
 * case-insensitive name. Returns the tag id in *id_out. */
mkt_error mkt_repo_tags_get_or_create(mkt_db *db, const char *name, long long *id_out);

/* Rename a tag. Returns MKT_ERR_IO when the new name is empty or already
 * used by another tag (case-insensitive). */
mkt_error mkt_repo_tags_rename(mkt_db *db, long long id, const char *new_name);

/* Delete a tag by id. Cascades to book_tags. */
mkt_error mkt_repo_tags_delete(mkt_db *db, long long id);

/* Assign a tag to a book. Duplicate assignment is ignored. */
mkt_error mkt_repo_tags_assign(mkt_db *db, long long book_id, long long tag_id);

/* Remove a tag assignment from a book. Missing assignment is ignored. */
mkt_error mkt_repo_tags_unassign(mkt_db *db, long long book_id, long long tag_id);

/* Remove every tag assignment from a book. */
mkt_error mkt_repo_tags_clear_book(mkt_db *db, long long book_id);

/* List the tags assigned to one book, ordered by name. */
mkt_error mkt_repo_tags_for_book(mkt_db *db, long long book_id, mkt_tag_list *out);

/* List the book ids assigned to one tag. Caller frees *ids_out. */
mkt_error mkt_repo_tags_book_ids(mkt_db *db, long long tag_id, long long **ids_out,
                                  size_t *count_out);

#endif /* MKT_STORAGE_REPO_TAGS_H */
