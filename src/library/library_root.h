#ifndef MKT_LIBRARY_LIBRARY_ROOT_H
#define MKT_LIBRARY_LIBRARY_ROOT_H

#include "core/errors.h"
#include "storage/db.h"

#include <stdbool.h>
#include <stddef.h>

/* Check that root exists, is a folder, and can be accessed. */
mkt_error mkt_library_validate_root(const char *root);

/* Read the saved library root. Returns false when no root is configured. */
bool mkt_library_get_root(mkt_db *db, char *out, size_t cap);

/* Validate, save and refresh categories for a new library root. */
mkt_error mkt_library_set_root(mkt_db *db, const char *root);

/* Scan folders under root and sync the categories table with the filesystem.
 * Does not delete or move any files. */
mkt_error mkt_library_refresh_categories(mkt_db *db, const char *root);

/* Category operations: filesystem first, then database. On a database
 * failure the filesystem change is rolled back when possible. */
mkt_error mkt_library_create_category(mkt_db *db, const char *root,
                                      const char *parent_rel, const char *name);
mkt_error mkt_library_rename_category(mkt_db *db, const char *root,
                                      long long category_id, const char *new_name);
mkt_error mkt_library_delete_category(mkt_db *db, const char *root,
                                      long long category_id);

#endif /* MKT_LIBRARY_LIBRARY_ROOT_H */
