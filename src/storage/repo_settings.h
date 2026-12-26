#ifndef MKT_STORAGE_REPO_SETTINGS_H
#define MKT_STORAGE_REPO_SETTINGS_H

#include "storage/db.h"

#include <stdbool.h>
#include <stddef.h>

/* Read a setting value into out. found is false when the key is missing. */
mkt_error mkt_settings_get(mkt_db *db, const char *key, char *out, size_t cap, bool *found);

/* Insert or replace a setting value. */
mkt_error mkt_settings_set(mkt_db *db, const char *key, const char *value);

/* Remove a setting. Missing key is not an error. */
mkt_error mkt_settings_remove(mkt_db *db, const char *key);

#endif /* MKT_STORAGE_REPO_SETTINGS_H */
