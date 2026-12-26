#ifndef MKT_STORAGE_REPO_COLLECTIONS_H
#define MKT_STORAGE_REPO_COLLECTIONS_H

#include "storage/db.h"

#include <stddef.h>

typedef struct mkt_collection {
    long long id;
    char name[256];
    char name_key[512];
    char description[1024];
} mkt_collection;

typedef struct mkt_collection_list {
    mkt_collection *items;
    size_t count;
    size_t cap;
} mkt_collection_list;

void mkt_collection_list_free(mkt_collection_list *list);

/* All collections ordered by name (case-insensitive). */
mkt_error mkt_repo_collections_list(mkt_db *db, mkt_collection_list *out);

/* Find one collection by id. Returns MKT_ERR_NOT_FOUND when missing. */
mkt_error mkt_repo_collections_find(mkt_db *db, long long id, mkt_collection *out);

/* Find one collection by name (case-insensitive). Returns MKT_ERR_NOT_FOUND when missing. */
mkt_error mkt_repo_collections_find_by_name(mkt_db *db, const char *name, mkt_collection *out);

/* Create the collection if missing, or reuse the existing one with the same
 * case-insensitive name. Returns the collection id in *id_out. */
mkt_error mkt_repo_collections_get_or_create(mkt_db *db, const char *name,
                                            const char *description, long long *id_out);

/* Rename a collection. Returns MKT_ERR_IO when the new name is empty or already
 * used by another collection (case-insensitive). */
mkt_error mkt_repo_collections_rename(mkt_db *db, long long id, const char *new_name);

/* Delete a collection by id. Cascades to collection_books. */
mkt_error mkt_repo_collections_delete(mkt_db *db, long long id);

/* Assign a book to a collection. Duplicate assignment is ignored. */
mkt_error mkt_repo_collections_assign(mkt_db *db, long long book_id, long long collection_id);

/* Remove a book from a collection. Missing assignment is ignored. */
mkt_error mkt_repo_collections_unassign(mkt_db *db, long long book_id, long long collection_id);

/* Remove every collection assignment from a book. */
mkt_error mkt_repo_collections_clear_book(mkt_db *db, long long book_id);

/* List the collections assigned to one book, ordered by name. */
mkt_error mkt_repo_collections_for_book(mkt_db *db, long long book_id,
                                       mkt_collection_list *out);

/* List the book ids assigned to one collection. Caller frees *ids_out. */
mkt_error mkt_repo_collections_book_ids(mkt_db *db, long long collection_id,
                                       long long **ids_out, size_t *count_out);

#endif /* MKT_STORAGE_REPO_COLLECTIONS_H */
