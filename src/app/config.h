#ifndef MKT_APP_CONFIG_H
#define MKT_APP_CONFIG_H

#include <stdbool.h>
#include <stddef.h>

#define MKT_APP_NAME "مكتبتي"
#define MKT_APP_ID "maktabati"
#define MKT_APP_VERSION "0.1.0"
#define MKT_APP_AUTHOR "Anes Diaf"

typedef struct mkt_config {
    char data_dir[1024];   /* app data folder, UTF-8 */
    char log_path[1200];   /* data_dir/logs/maktabati.log */
    char db_path[1200];    /* data_dir/maktabati.db */
    char backup_dir[1200]; /* data_dir/backups */
} mkt_config;

/* Resolve the data folder, create the data, logs and backups folders, and
 * fill paths. User settings live in SQLite (T03).
 * Returns false on failure; cfg paths are then empty. */
bool mkt_config_load(mkt_config *cfg);

/* Write "© <current year> Anes Diaf" (UTF-8). The year is read at call time. */
void mkt_copyright_line(char *out, size_t cap);

#endif /* MKT_APP_CONFIG_H */
