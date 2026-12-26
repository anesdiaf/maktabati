#ifndef MKT_STORAGE_REPO_CATEGORIES_H
#define MKT_STORAGE_REPO_CATEGORIES_H

#include "storage/db.h"

#include <stddef.h>

typedef struct mkt_category {
    long long id;
    long long parent_id; /* 0 for a top-level category */
    char name[256];
    char rel_path[1024];
    char rel_path_key[1024];
} mkt_category;

typedef struct mkt_category_list {
    mkt_category *items;
    size_t count;
    size_t cap;
} mkt_category_list;

void mkt_category_list_free(mkt_category_list *list);

/* All categories ordered by rel_path. */
mkt_error mkt_repo_categories_list(mkt_db *db, mkt_category_list *out);

/* Find one category by id. Returns MKT_ERR_NOT_FOUND when it does not exist. */
mkt_error mkt_repo_categories_find(mkt_db *db, long long id, mkt_category *out);

/* Insert a category or update its parent and name when rel_path_key exists.
 * parent_key is NULL or "" for a top-level category. */
mkt_error mkt_repo_categories_upsert(mkt_db *db, const char *parent_key,
                                     const char *name, const char *rel_path,
                                     const char *rel_path_key, long long *id_out);

/* Delete a category row by key. Child categories block deletion (FK RESTRICT). */
mkt_error mkt_repo_categories_delete_by_key(mkt_db *db, const char *rel_path_key);

/* Rename a category folder in the database: the category row, its descendant
 * categories, and book paths under the old prefix. Caller wraps in a
 * transaction as needed (this function runs its own transaction). */
mkt_error mkt_repo_categories_rename_tree(mkt_db *db, long long id,
                                          const char *old_rel, const char *old_key,
                                          const char *new_name, const char *new_rel,
                                          const char *new_key);

#endif /* MKT_STORAGE_REPO_CATEGORIES_H */
