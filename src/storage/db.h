#ifndef MKT_STORAGE_DB_H
#define MKT_STORAGE_DB_H

#include "core/errors.h"

#include <sqlite3.h>
#include <stdbool.h>

/* Single SQLite connection wrapper. One connection is owned by one thread
 * (the worker thread later). All SQL stays in src/storage/. */
typedef struct mkt_db {
    sqlite3 *handle;
} mkt_db;

/* Open or create the database file, enable foreign keys, WAL and a busy
 * timeout. Returns MKT_OK or MKT_ERR_IO. */
mkt_error mkt_db_open(mkt_db *db, const char *path);

void mkt_db_close(mkt_db *db);

/* Run one SQL statement or script. */
mkt_error mkt_db_exec(mkt_db *db, const char *sql);

/* Prepare a statement. Caller finalizes it with sqlite3_finalize. */
mkt_error mkt_db_prepare(mkt_db *db, const char *sql, sqlite3_stmt **out);

/* Last error text of the connection. Never NULL; empty when none. */
const char *mkt_db_errmsg(const mkt_db *db);

/* Explicit transaction helpers. Nested transactions are not supported. */
mkt_error mkt_db_begin(mkt_db *db);
mkt_error mkt_db_commit(mkt_db *db);
void mkt_db_rollback(mkt_db *db);

#endif /* MKT_STORAGE_DB_H */
