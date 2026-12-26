#include "app/config.h"

#include "platform/data_dir.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

bool mkt_config_load(mkt_config *cfg) {
    memset(cfg, 0, sizeof *cfg);
    if (!mkt_data_dir(cfg->data_dir, sizeof cfg->data_dir)) return false;

    char logs_dir[1100];
    if (!mkt_path_join(cfg->data_dir, "logs", logs_dir, sizeof logs_dir)) {
        cfg->data_dir[0] = '\0';
        return false;
    }
    if (!mkt_path_join(cfg->data_dir, "backups", cfg->backup_dir, sizeof cfg->backup_dir) ||
        !mkt_path_join(cfg->data_dir, "maktabati.db", cfg->db_path, sizeof cfg->db_path)) {
        cfg->data_dir[0] = '\0';
        return false;
    }
    if (!mkt_dir_create(cfg->data_dir) || !mkt_dir_create(logs_dir) ||
        !mkt_dir_create(cfg->backup_dir)) {
        cfg->data_dir[0] = '\0';
        return false;
    }
    if (!mkt_path_join(logs_dir, "maktabati.log", cfg->log_path, sizeof cfg->log_path)) {
        cfg->log_path[0] = '\0';
    }
    return true;
}

void mkt_copyright_line(char *out, size_t cap) {
    time_t now = time(NULL);
    struct tm *tm_now = localtime(&now);
    int year = tm_now ? tm_now->tm_year + 1900 : 0;
    snprintf(out, cap, "\xC2\xA9 %d " MKT_APP_AUTHOR, year);
}
