#ifndef MKT_STORAGE_MIGRATE_H
#define MKT_STORAGE_MIGRATE_H

#include "storage/db.h"

/* Highest schema version recorded in schema_migrations. Returns 0 for a new
 * database. On an error, returns -1. */
int mkt_migrate_current_version(mkt_db *db);

/* Apply all pending migrations, each in one transaction. Before upgrading an
 * existing database (version > 0), write a backup into backup_dir with
 * VACUUM INTO (created if missing). Migrations are safe to re-run.
 * Returns MKT_OK or an error (database stays at the last good version). */
mkt_error mkt_migrate(mkt_db *db, const char *backup_dir);

/* Write a consistent copy of the database to backup_path (VACUUM INTO).
 * Fails if the file already exists. */
mkt_error mkt_db_backup(mkt_db *db, const char *backup_path);

/* Latest schema version compiled into the app. */
int mkt_migrate_latest_version(void);

#endif /* MKT_STORAGE_MIGRATE_H */
