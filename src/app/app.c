#include "app/app.h"

#include "app/config.h"
#include "app/log.h"
#include "storage/db.h"
#include "storage/migrate.h"
#include "ui/shell.h"
#include "ui/strings.h"

#include <cui/cui.h>
#include <cui/cui_app.h>

#include <string.h>

typedef struct mkt_app {
    mkt_config config;
    mkt_shell_state shell;
    mkt_db db;
    bool db_ready;
} mkt_app;

static void app_frame(cui_ctx *ui, void *user) {
    mkt_app *app = user;
    static bool fonts_ready = false;
    if (!fonts_ready) {
        mkt_ui_apply_fonts(ui, &app->shell);
        fonts_ready = true;
    }
    cui_column(ui, .width = CUI_FILL, .height = CUI_FILL) {
        cui_title_bar(ui, "title", .icon = NULL, .title = NULL) {
            cui_texture title_logo = mkt_ui_load_logo(ui);
            if (title_logo) cui_image(ui, title_logo, .width = CUI_PX(18), .height = CUI_PX(18));
            cui_gap(ui, 6);
            cui_text(ui, mkt_tr(MKT_S_WINDOW_TITLE), .font = CUI_FONT_MEDIUM, .size = 13.0f);
        }
        mkt_shell_render(ui, &app->shell, &app->config);
    }
}

static void open_storage(mkt_app *app) {
    mkt_error err = mkt_db_open(&app->db, app->config.db_path);
    if (err != MKT_OK) {
        MKT_LOG_ERROR("Cannot open database at %s: %s", app->config.db_path, mkt_error_name(err));
        return;
    }
    err = mkt_migrate(&app->db, app->config.backup_dir);
    if (err != MKT_OK) {
        MKT_LOG_ERROR("Database migration failed: %s (%s)", mkt_error_name(err), mkt_db_errmsg(&app->db));
        mkt_db_close(&app->db);
        return;
    }
    app->db_ready = true;
    MKT_LOG_INFO("Database ready, schema version %d", mkt_migrate_current_version(&app->db));
}

int mkt_app_run(void) {
    mkt_app app;
    memset(&app, 0, sizeof app);

    bool configured = mkt_config_load(&app.config);
    if (configured) {
        if (mkt_log_open(app.config.log_path)) {
            MKT_LOG_INFO("Maktabati %s starting", MKT_APP_VERSION);
        }
        open_storage(&app);
        mkt_shell_state_init(&app.shell, app.db_ready ? &app.db : NULL, app.config.db_path);
    }

    cui_app_desc desc;
    memset(&desc, 0, sizeof desc);
    desc.title = mkt_tr(MKT_S_WINDOW_TITLE);
    desc.width = 1000;
    desc.height = 700;
    desc.min_width = 480;
    desc.min_height = 360;
    desc.app_id = MKT_APP_ID;
    desc.custom_title_bar = true;

    int rc = cui_app_run(&desc, app_frame, &app);

    if (configured) {
        MKT_LOG_INFO("Maktabati exiting with code %d", rc);
    }
    mkt_shell_state_free(&app.shell);
    if (app.db_ready) mkt_db_close(&app.db);
    mkt_log_close();
    return rc;
}
