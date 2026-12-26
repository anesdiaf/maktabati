#include "storage/db.h"

#include <stddef.h>

mkt_error mkt_db_open(mkt_db *db, const char *path) {
    if (!db || !path || path[0] == '\0') return MKT_ERR_PATH;
    db->handle = NULL;
    int rc = sqlite3_open_v2(path, &db->handle,
                             SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);
    if (rc != SQLITE_OK) {
        if (db->handle) {
            sqlite3_close(db->handle);
            db->handle = NULL;
        }
        return MKT_ERR_IO;
    }
    if (mkt_db_exec(db, "PRAGMA foreign_keys=ON;") != MKT_OK) {
        mkt_db_close(db);
        return MKT_ERR_IO;
    }
    if (mkt_db_exec(db, "PRAGMA journal_mode=WAL;") != MKT_OK ||
        mkt_db_exec(db, "PRAGMA synchronous=NORMAL;") != MKT_OK ||
        mkt_db_exec(db, "PRAGMA busy_timeout=5000;") != MKT_OK) {
        mkt_db_close(db);
        return MKT_ERR_IO;
    }
    return MKT_OK;
}

void mkt_db_close(mkt_db *db) {
    if (!db || !db->handle) return;
    sqlite3_close(db->handle);
    db->handle = NULL;
}

mkt_error mkt_db_exec(mkt_db *db, const char *sql) {
    if (!db || !db->handle || !sql) return MKT_ERR_IO;
    char *err = NULL;
    int rc = sqlite3_exec(db->handle, sql, NULL, NULL, &err);
    if (err) sqlite3_free(err);
    return rc == SQLITE_OK ? MKT_OK : MKT_ERR_IO;
}

mkt_error mkt_db_prepare(mkt_db *db, const char *sql, sqlite3_stmt **out) {
    if (!db || !db->handle || !sql || !out) return MKT_ERR_IO;
    *out = NULL;
    int rc = sqlite3_prepare_v2(db->handle, sql, -1, out, NULL);
    if (rc != SQLITE_OK) {
        if (*out) {
            sqlite3_finalize(*out);
            *out = NULL;
        }
        return MKT_ERR_IO;
    }
    return MKT_OK;
}

const char *mkt_db_errmsg(const mkt_db *db) {
    if (!db || !db->handle) return "";
    const char *msg = sqlite3_errmsg(db->handle);
    return msg ? msg : "";
}

mkt_error mkt_db_begin(mkt_db *db) {
    return mkt_db_exec(db, "BEGIN IMMEDIATE;");
}

mkt_error mkt_db_commit(mkt_db *db) {
    return mkt_db_exec(db, "COMMIT;");
}

void mkt_db_rollback(mkt_db *db) {
    if (!db || !db->handle) return;
    if (!sqlite3_get_autocommit(db->handle)) {
        sqlite3_exec(db->handle, "ROLLBACK;", NULL, NULL, NULL);
    }
}
