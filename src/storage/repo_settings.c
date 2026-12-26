#include "storage/repo_settings.h"

#include <string.h>

mkt_error mkt_settings_get(mkt_db *db, const char *key, char *out, size_t cap, bool *found) {
    if (!key || !out || cap == 0) return MKT_ERR_IO;
    if (found) *found = false;
    out[0] = '\0';

    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "SELECT value FROM settings WHERE key = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    mkt_error err = MKT_OK;
    if (rc == SQLITE_ROW) {
        const unsigned char *value = sqlite3_column_text(stmt, 0);
        size_t len = value ? strlen((const char *)value) : 0;
        if (len >= cap) {
            err = MKT_ERR_IO;
        } else {
            if (value) memcpy(out, value, len);
            out[len] = '\0';
            if (found) *found = true;
        }
    } else if (rc != SQLITE_DONE) {
        err = MKT_ERR_IO;
    }
    sqlite3_finalize(stmt);
    return err;
}

mkt_error mkt_settings_set(mkt_db *db, const char *key, const char *value) {
    if (!key || !value) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "INSERT INTO settings(key, value) VALUES (?1, ?2) "
            "ON CONFLICT(key) DO UPDATE SET value = excluded.value;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, value, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MKT_OK : MKT_ERR_IO;
}

mkt_error mkt_settings_remove(mkt_db *db, const char *key) {
    if (!key) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "DELETE FROM settings WHERE key = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MKT_OK : MKT_ERR_IO;
}
