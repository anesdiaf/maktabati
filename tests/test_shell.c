#include "ui/shell.h"
#include "ui/strings.h"

#include "library/library_root.h"
#include "platform/data_dir.h"
#include "storage/db.h"
#include "storage/migrate.h"
#include "storage/repo_books.h"
#include "storage/repo_settings.h"

#include <cui/cui.h>
#include <cui/cui_render.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static int g_failures = 0;

static void check(int cond, const char *what) {
    if (!cond) {
        printf("FAIL: %s\n", what);
        g_failures++;
    }
}

/* T12: insert synthetic catalogue rows directly (no files on disk) so the
 * shell can be exercised with a large library. */
static int insert_synthetic_books(mkt_db *db, int count) {
    if (mkt_db_begin(db) != MKT_OK) return 0;
    int inserted = 0;
    for (int i = 0; i < count; i++) {
        char sql[900];
        int year = 2000 + (i % 50);
        snprintf(sql, sizeof sql,
                 "INSERT INTO books (filename, rel_path, rel_path_key, format, title, title_key, "
                 "pub_year, added_at) VALUES ('synthetic-%04d.epub', "
                 "'synthetic/synthetic-%04d.epub', 'synthetic/synthetic-%04d.epub', 'epub', "
                 "'A Book %04d', 'a book %04d', %d, '2024-01-01T%02d:%02d:00.000Z');",
                 i, i, i, i, i, year, i / 60, i % 60);
        if (mkt_db_exec(db, sql) != MKT_OK) break;
        inserted++;
    }
    if (mkt_db_commit(db) != MKT_OK) {
        mkt_db_rollback(db);
        return 0;
    }
    return inserted;
}

/* Insert catalogue rows in one category for the category checks. */
static int insert_category_books(mkt_db *db, long long category_id, const char *prefix, int count) {
    if (mkt_db_begin(db) != MKT_OK) return 0;
    int inserted = 0;
    for (int i = 0; i < count; i++) {
        char sql[1400];
        char category[32];
        if (category_id > 0) snprintf(category, sizeof category, "%lld", category_id);
        else snprintf(category, sizeof category, "NULL");
        snprintf(sql, sizeof sql,
                 "INSERT INTO books (filename, rel_path, rel_path_key, format, title, "
                 "title_key, category_id, added_at) VALUES ('%s-%02d.epub', "
                 "'board/%s-%02d.epub', 'board/%s-%02d.epub', 'epub', '%s %02d', "
                 "'%s %02d', %s, '2024-01-01T00:00:%02d.000Z');",
                 prefix, i, prefix, i, prefix, i, prefix, i, prefix, i, category, i);
        if (mkt_db_exec(db, sql) != MKT_OK) break;
        inserted++;
    }
    if (mkt_db_commit(db) != MKT_OK) {
        mkt_db_rollback(db);
        return 0;
    }
    return inserted;
}

static long long category_id_by_rel(const mkt_shell_state *state, const char *rel) {
    for (size_t i = 0; i < state->cats.count; i++) {
        if (strcmp(state->cats.items[i].rel_path, rel) == 0) return state->cats.items[i].id;
    }
    return 0;
}

static size_t category_count_by_rel(const mkt_shell_state *state, const char *rel) {
    for (size_t i = 0; i < state->cats.count; i++) {
        if (strcmp(state->cats.items[i].rel_path, rel) == 0) {
            return i + 1 < state->cat_counts_count ? state->cat_counts[i + 1] : 0;
        }
    }
    return 0;
}

static size_t main_category_count(const mkt_shell_state *state) {
    size_t count = 0;
    for (size_t i = 0; i < state->cats.count; i++) {
        if (state->cats.items[i].parent_id == 0) count++;
    }
    return count;
}

static void run(cui_ctx *ui, mkt_shell_state *state, int frames) {
    mkt_config cfg;
    memset(&cfg, 0, sizeof cfg);
    for (int i = 0; i < frames; i++) {
        cui_begin_frame(ui, 1.0f / 60.0f);
        mkt_shell_render(ui, state, &cfg);
        cui_end_frame(ui);
    }
}

static void tap_key(cui_ctx *ui, mkt_shell_state *state, cui_key key) {
    cui_input_key(ui, key, true, 0);
    run(ui, state, 1);
    cui_input_key(ui, key, false, 0);
    run(ui, state, 2);
}

/* Click the center of a component drawn on the previous frame. */
static bool click_component(cui_ctx *ui, mkt_shell_state *state, const char *id) {
    cui_rect r = cui_get_rect(ui, cui_make_id(ui, id));
    if (r.w <= 0.0f || r.h <= 0.0f) return false;
    cui_input_mouse_move(ui, r.x + r.w * 0.5f, r.y + r.h * 0.5f);
    run(ui, state, 1);
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    run(ui, state, 1);
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    run(ui, state, 4);
    return true;
}

/* Right click the center of a component id drawn on the previous frame. */
static bool right_click_id(cui_ctx *ui, mkt_shell_state *state, cui_id id) {
    cui_rect r = cui_get_rect(ui, id);
    if (r.w <= 0.0f || r.h <= 0.0f) return false;
    cui_input_mouse_move(ui, r.x + r.w * 0.5f, r.y + r.h * 0.5f);
    run(ui, state, 2);
    cui_input_mouse_button(ui, CUI_MOUSE_RIGHT, true);
    run(ui, state, 1);
    cui_input_mouse_button(ui, CUI_MOUSE_RIGHT, false);
    run(ui, state, 2);
    return true;
}

/* Right click the center of a component drawn on the previous frame. */
static bool right_click_component(cui_ctx *ui, mkt_shell_state *state, const char *id) {
    return right_click_id(ui, state, cui_make_id(ui, id));
}

/* CUI tree nodes hash the stable "###category-<id>" label part inside their
 * parent's id scope and xor the tree component salt. parent_id > 0 addresses a
 * direct child of that category, matching the Categories List tree. */
static cui_id category_tree_node_id(cui_ctx *ui, long long parent_id, long long category_id) {
    char key[64];
    if (parent_id > 0) {
        char parent_key[64];
        snprintf(parent_key, sizeof parent_key, "###category-%lld", parent_id);
        cui_push_id(ui, parent_key);
    }
    snprintf(key, sizeof key, "###category-%lld", category_id);
    cui_id id = cui_make_id(ui, key) ^ 0x7EEE0007u;
    if (parent_id > 0) cui_pop_id(ui);
    return id;
}

static void tap_shortcut(cui_ctx *ui, mkt_shell_state *state, cui_key key, int mods) {
    cui_input_key(ui, key, true, mods);
    run(ui, state, 1);
    cui_input_key(ui, key, false, mods);
    run(ui, state, 2);
}

/* Optional visual check: write the last frame when the named env var is set. */
static void write_shot(cui_ctx *ui, cui_sw_renderer *sw, const char *env_name) {
    const char *path = getenv(env_name);
    if (!path || !path[0]) return;
    const cui_draw_data *dd = cui_get_draw_data(ui);
    if (!dd || dd->width_px <= 0 || dd->height_px <= 0) return;
    int w = dd->width_px, h = dd->height_px;
    unsigned char *px = malloc((size_t)w * (size_t)h * 4u);
    if (!px) return;
    cui_sw_render(sw, dd, px, w, h, w * 4, CUI_SW_RGBA);
    if (cui_write_png(path, px, w, h, w * 4)) printf("test_shell: wrote %s\n", path);
    else printf("test_shell: could not write %s\n", path);
    free(px);
}

int main(void) {
#ifdef _WIN32
    _putenv_s("MAKTABATI_DATA_DIR", "test_shell_tmp/data");
#else
    setenv("MAKTABATI_DATA_DIR", "test_shell_tmp/data", 1);
#endif
    cui_sw_renderer *sw = cui_sw_create();
    if (!sw) {
        printf("FAIL: cannot create software renderer\n");
        return 1;
    }
    cui_ctx *ui = cui_create(&(cui_ctx_desc){ .renderer = cui_sw_iface(sw) });
    if (!ui) {
        printf("FAIL: cannot create CUI context\n");
        cui_sw_destroy(sw);
        return 1;
    }
    cui_set_viewport(ui, 1000, 700, 1);
    mkt_ui_init_fonts(ui);
    cui_set_reduced_motion(ui, true);

    mkt_shell_state state;
    memset(&state, 0, sizeof state);
    check(state.page == MKT_PAGE_LIBRARY, "initial page is Library");

    /* Keyboard navigation: Tab moves through the sidebar items, Enter selects. */
    run(ui, &state, 3);
    tap_key(ui, &state, CUI_KEY_TAB);
    tap_key(ui, &state, CUI_KEY_TAB);
    tap_key(ui, &state, CUI_KEY_ENTER);
    check(state.page != MKT_PAGE_LIBRARY, "keyboard selection changes the active page");
    mkt_page selected = state.page;
    printf("test_shell: selected page after Tab Tab Enter = %d\n", (int)selected);

    /* Narrow layout: the sidebar hides and the Menu button opens the drawer. */
    cui_set_viewport(ui, 600, 700, 1);
    state.page = MKT_PAGE_LIBRARY;
    run(ui, &state, 3);
    check(!state.drawer_open, "drawer starts closed");
    cui_input_mouse_move(ui, 56, 42);
    run(ui, &state, 1);
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    run(ui, &state, 1);
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    run(ui, &state, 3);
    check(state.drawer_open, "Menu button opens the narrow drawer");

#ifdef _WIN32
    /* Startup scan: the shell starts a scan when a root is set, and the
     * interface finishes it on a later frame. */
    mkt_dir_create("test_shell_tmp");
    mkt_dir_create("test_shell_tmp/root");
    FILE *f = fopen("test_shell_tmp/root/book.pdf", "wb");
    if (f) { fputs("x", f); fclose(f); }
    remove("test_shell_tmp/ui.db");
    remove("test_shell_tmp/ui.db-wal");
    remove("test_shell_tmp/ui.db-shm");

    mkt_db db;
    check(mkt_db_open(&db, "test_shell_tmp/ui.db") == MKT_OK, "open shell test database");
    check(mkt_migrate(&db, "test_shell_tmp/backups") == MKT_OK, "migrate shell test database");
    check(mkt_library_set_root(&db, "test_shell_tmp/root") == MKT_OK, "set shell test root");

    mkt_shell_state scan_state;
    long long shell_book_id = 0;
    mkt_shell_state_init(&scan_state, &db, "test_shell_tmp/ui.db");
    check(scan_state.scan_job != NULL, "startup scan starts automatically");
    check(scan_state.watcher != NULL, "folder watcher starts with the root");
    cui_set_viewport(ui, 1000, 700, 1);
    scan_state.page = MKT_PAGE_LIBRARY;
    for (int i = 0; i < 300 && scan_state.scan_job != NULL; i++) {
        run(ui, &scan_state, 1);
        if (scan_state.scan_job) Sleep(10);
    }
    check(scan_state.scan_job == NULL, "startup scan finishes through the UI loop");
    check(scan_state.scan_finished, "scan finished state set");
    check(scan_state.has_scan_report && scan_state.scan_report.files_found == 1,
          "startup scan found the book file");
    check(scan_state.total_books == 1, "dashboard total books is loaded");
    check(scan_state.missing_books == 0, "dashboard missing count is loaded");
    check(scan_state.format_counts[0] == 1, "dashboard counts the PDF book");
    check(scan_state.cat_counts_count >= 1 && scan_state.cat_counts[0] == 1,
          "root column counts the book with no category");
    check(scan_state.books.count == 1, "the library loads the scanned book");
    shell_book_id = scan_state.books.items[0].id;

    /* The library folder lives on the Settings page and the dashboard renders. */
    scan_state.page = MKT_PAGE_SETTINGS;
    run(ui, &scan_state, 3);
    scan_state.page = MKT_PAGE_LIBRARY;
    run(ui, &scan_state, 3);

    /* The Library page always renders its fixed simple results list; the
     * book presentation views live on the Categories page. The details
     * dialog opens and closes. */
    check(scan_state.categories_view == MKT_CATEGORIES_VIEW_GRID &&
          MKT_CATEGORIES_VIEW_GRID == 0 && MKT_CATEGORIES_VIEW_COUNT == 2,
          "categories grid is the default and only Grid and List views exist");
    check(scan_state.browser_state == MKT_LIBRARY_BROWSER_IDLE && scan_state.built_books == 0,
          "library page shows only the search section without a query");
    run(ui, &scan_state, 2);
    check(mkt_shell_set_categories_view(&scan_state, MKT_CATEGORIES_VIEW_GRID),
          "categories grid view is saved as the preference");
    check(mkt_shell_set_categories_view(&scan_state, MKT_CATEGORIES_VIEW_LIST),
          "categories list view is saved as the preference");
    check(!mkt_shell_set_categories_view(&scan_state, MKT_CATEGORIES_VIEW_COUNT),
          "unknown categories view is rejected");
    run(ui, &scan_state, 2);
    check(mkt_shell_open_book_details(&scan_state, scan_state.books.items[0].id),
          "book details open for an existing book");
    check(scan_state.dialog == MKT_DIALOG_BOOK_DETAILS, "details dialog is active");
    check(scan_state.details_loaded && scan_state.details.id == scan_state.books.items[0].id,
          "book details are loaded");
    run(ui, &scan_state, 3);

    /* T11: the details view opens the metadata editor, validates, saves, and
     * reloads the edited fields. The source document is not touched. */
    check(mkt_shell_open_metadata_edit(&scan_state),
          "metadata editor opens for loaded details");
    check(scan_state.dialog == MKT_DIALOG_EDIT_METADATA,
          "metadata editor dialog is active");
    snprintf(scan_state.edit_title, sizeof scan_state.edit_title, "Edited Shell Book");
    snprintf(scan_state.edit_authors, sizeof scan_state.edit_authors, "Shell Author");
    snprintf(scan_state.edit_publisher, sizeof scan_state.edit_publisher, "Shell Press");
    snprintf(scan_state.edit_year, sizeof scan_state.edit_year, "not-a-year");
    snprintf(scan_state.edit_country, sizeof scan_state.edit_country, "Algeria");
    snprintf(scan_state.edit_language, sizeof scan_state.edit_language, "ar");
    snprintf(scan_state.edit_identifiers, sizeof scan_state.edit_identifiers, "ISBN-SHELL");
    snprintf(scan_state.edit_description, sizeof scan_state.edit_description,
             "Edited from the shell test.");
    run(ui, &scan_state, 3);
    check(!mkt_shell_save_metadata_edit(&scan_state),
          "invalid year blocks saving metadata");
    check(scan_state.dialog == MKT_DIALOG_EDIT_METADATA &&
          scan_state.dialog_error[0] != '\0',
          "metadata editor shows a validation error and stays open");
    run(ui, &scan_state, 2);
    write_shot(ui, sw, "MKT_SHELL_EDIT_SHOT");
    snprintf(scan_state.edit_year, sizeof scan_state.edit_year, "1984");
    check(mkt_shell_save_metadata_edit(&scan_state), "valid metadata save succeeds");
    check(scan_state.dialog == MKT_DIALOG_BOOK_DETAILS && scan_state.details_loaded,
          "save returns to loaded book details");
    check(strcmp(scan_state.details.title, "Edited Shell Book") == 0 &&
          scan_state.details.pub_year == 1984 &&
          strcmp(scan_state.details.publisher, "Shell Press") == 0 &&
          strcmp(scan_state.details.country, "Algeria") == 0 &&
          strcmp(scan_state.details.language, "ar") == 0 &&
          strcmp(scan_state.details.identifiers, "ISBN-SHELL") == 0 &&
          strcmp(scan_state.details.description, "Edited from the shell test.") == 0 &&
          scan_state.details.author_count == 1 &&
          strcmp(scan_state.details.authors[0], "Shell Author") == 0 &&
          (scan_state.details.user_fields &
           (MKT_BOOK_FIELD_TITLE | MKT_BOOK_FIELD_YEAR)) ==
              (MKT_BOOK_FIELD_TITLE | MKT_BOOK_FIELD_YEAR),
          "saved metadata is reloaded into the details view");
    run(ui, &scan_state, 3);
    write_shot(ui, sw, "MKT_SHELL_DETAILS_SHOT");

    /* T11: Arabic metadata is saved as Unicode and shown in the editor. */
    check(mkt_shell_open_metadata_edit(&scan_state),
          "metadata editor reopens with saved fields");
    snprintf(scan_state.edit_title, sizeof scan_state.edit_title, "كتاب تجريبي");
    snprintf(scan_state.edit_authors, sizeof scan_state.edit_authors, "أنس ضياف");
    snprintf(scan_state.edit_publisher, sizeof scan_state.edit_publisher, "دار النشر");
    snprintf(scan_state.edit_language, sizeof scan_state.edit_language, "العربية");
    snprintf(scan_state.edit_description, sizeof scan_state.edit_description,
             "وصف الكتاب باللغة العربية.");
    check(mkt_shell_save_metadata_edit(&scan_state), "save Arabic metadata");
    check(strcmp(scan_state.details.title, "كتاب تجريبي") == 0 &&
          scan_state.details.author_count == 1 &&
          strcmp(scan_state.details.authors[0], "أنس ضياف") == 0 &&
          strcmp(scan_state.details.description,
                 "وصف الكتاب باللغة العربية.") == 0,
          "Arabic metadata reloads as Unicode");
    check(mkt_shell_open_metadata_edit(&scan_state),
          "metadata editor opens with Arabic values");
    run(ui, &scan_state, 3);
    write_shot(ui, sw, "MKT_SHELL_ARABIC_SHOT");
    check(scan_state.edit_active_field == -1,
          "shaped Arabic values start in display mode");

    /* Clicking a shaped value opens its text field with a live shaped preview. */
    cui_input_mouse_move(ui, 500, 190);
    run(ui, &scan_state, 1);
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    run(ui, &scan_state, 1);
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    run(ui, &scan_state, 2);
    check(scan_state.edit_active_field == 0,
          "clicking a shaped value opens its text field");
    write_shot(ui, sw, "MKT_SHELL_ARABIC_ACTIVE_SHOT");

    tap_key(ui, &scan_state, CUI_KEY_ESCAPE);
    check(scan_state.edit_active_field == -1 &&
          scan_state.dialog == MKT_DIALOG_EDIT_METADATA,
          "Escape first leaves the metadata text field");
    tap_key(ui, &scan_state, CUI_KEY_ESCAPE);
    check(scan_state.dialog == MKT_DIALOG_BOOK_DETAILS,
          "Escape in the metadata editor returns to details");
    tap_key(ui, &scan_state, CUI_KEY_ESCAPE);
    check(scan_state.dialog != MKT_DIALOG_BOOK_DETAILS, "Escape closes the details dialog");
    check(!mkt_shell_open_book_details(&scan_state, 999999),
          "book details reject an unknown book");

    /* Clipboard paste card renders on the Categories page. */
    scan_state.clipboard_book_id = scan_state.books.items[0].id;
    scan_state.clipboard_cut = true;
    scan_state.page = MKT_PAGE_CATEGORIES;
    run(ui, &scan_state, 3);
    scan_state.page = MKT_PAGE_LIBRARY;
    run(ui, &scan_state, 3);
    scan_state.clipboard_book_id = 0;
    scan_state.clipboard_cut = false;

    /* Destructive confirmations opened from the details modal return to it. */
    check(mkt_shell_open_book_details(&scan_state, shell_book_id),
          "reopen book details for confirmation checks");
    scan_state.dialog = MKT_DIALOG_REMOVE_BOOK;
    run(ui, &scan_state, 3);
    tap_key(ui, &scan_state, CUI_KEY_ESCAPE);
    check(scan_state.dialog == MKT_DIALOG_BOOK_DETAILS &&
          scan_state.details_loaded,
          "cancelling Remove from Library returns to book details");
    scan_state.dialog = MKT_DIALOG_DELETE_BOOK_FILE;
    run(ui, &scan_state, 3);
    tap_key(ui, &scan_state, CUI_KEY_ESCAPE);
    check(scan_state.dialog == MKT_DIALOG_BOOK_DETAILS &&
          scan_state.details_loaded,
          "cancelling Delete File returns to book details");
    tap_key(ui, &scan_state, CUI_KEY_ESCAPE);
    check(scan_state.dialog == MKT_DIALOG_NONE, "Escape closes the details modal");

    /* Real-time change: a new file in the folder makes the shell rescan. */
    FILE *f2 = fopen("test_shell_tmp/root/second.docx", "wb");
    if (f2) { fputs("y", f2); fclose(f2); }
    bool rescanned = false;
    for (int i = 0; i < 600 && !rescanned; i++) {
        run(ui, &scan_state, 1);
        if (scan_state.scan_job == NULL && scan_state.has_scan_report &&
            scan_state.scan_report.files_found == 2 && scan_state.scan_report.books_added == 1) {
            rescanned = true;
        }
        if (!rescanned) Sleep(10);
    }
    check(rescanned, "watcher triggers a rescan for a new file");

    /* T12: sorting, the virtualized list, category views, and persistence. */
    const int synthetic_count = 600;
    check(scan_state.books.count == 2, "two scanned books are loaded before synthetic rows");
    check(insert_synthetic_books(&db, synthetic_count) == synthetic_count,
          "synthetic library rows are inserted");
    mkt_shell_refresh_library(&scan_state);
    check(scan_state.books.count == (size_t)(2 + synthetic_count) &&
          scan_state.total_books == (size_t)(2 + synthetic_count),
          "all synthetic books are loaded into the library view data");
    check(scan_state.book_order != NULL,
          "book order is initialized on refresh");

    check(!mkt_shell_set_library_sort(&scan_state, MKT_LIBRARY_SORT_COUNT, true),
          "unknown sort field is rejected");
    check(mkt_shell_set_library_sort(&scan_state, MKT_LIBRARY_SORT_FILENAME, true),
          "sort by filename ascending");
    const mkt_book_list_item *first = mkt_shell_book_in_order(&scan_state, 0);
    check(first && strcmp(first->filename, "book.pdf") == 0,
          "filename ascending puts book.pdf first");
    check(mkt_shell_set_library_sort(&scan_state, MKT_LIBRARY_SORT_FILENAME, false),
          "sort by filename descending");
    first = mkt_shell_book_in_order(&scan_state, 0);
    check(first && strcmp(first->filename, "synthetic-0599.epub") == 0,
          "filename descending puts the last synthetic file first");
    check(mkt_shell_set_library_sort(&scan_state, MKT_LIBRARY_SORT_YEAR, true),
          "sort by year ascending");
    first = mkt_shell_book_in_order(&scan_state, 0);
    check(first && first->pub_year == 1984, "year ascending puts 1984 first");
    check(mkt_shell_book_in_order(&scan_state, scan_state.books.count - 1)->pub_year == 0,
          "books without a year sort last ascending");
    check(mkt_shell_set_library_sort(&scan_state, MKT_LIBRARY_SORT_YEAR, false),
          "sort by year descending");
    first = mkt_shell_book_in_order(&scan_state, 0);
    check(first && first->pub_year == 2049, "year descending puts 2049 first");
    check(mkt_shell_book_in_order(&scan_state, scan_state.books.count - 1)->pub_year == 0,
          "books without a year stay last descending");
    check(mkt_shell_set_library_sort(&scan_state, MKT_LIBRARY_SORT_AUTHOR, true),
          "sort by author");
    first = mkt_shell_book_in_order(&scan_state, 0);
    check(first && first->author[0] != '\0', "books with an author sort before unknown authors");
    check(mkt_shell_set_library_sort(&scan_state, MKT_LIBRARY_SORT_ADDED, true),
          "sort by date added");
    first = mkt_shell_book_in_order(&scan_state, 0);
    check(first && strcmp(first->filename, "synthetic-0000.epub") == 0,
          "date-added ascending puts the earliest added book first");
    check(mkt_shell_set_library_sort(&scan_state, MKT_LIBRARY_SORT_TITLE, true),
          "sort by title");
    first = mkt_shell_book_in_order(&scan_state, 0);
    check(first && strcmp(first->title, "A Book 0000") == 0,
          "title ascending puts the first synthetic title first");

    /* T13: search text, combined filters, relevance sort, no-results state,
     * and clear-all through the shell API. The library holds 602 books. */
    check(mkt_shell_set_search_text(&scan_state, "A Book 0001"),
          "search text is set through the shell API");
    run(ui, &scan_state, 4);
    check(scan_state.query.text[0] != '\0' && scan_state.books.count == 1 &&
          strcmp(scan_state.books.items[0].filename, "synthetic-0001.epub") == 0,
          "search text narrows the library to the matching book");
    check(scan_state.library_sort == MKT_LIBRARY_SORT_RELEVANCE,
          "search text switches the sort to relevance");
    check(scan_state.search_info.used_fts, "shell search uses the FTS index");
    write_shot(ui, sw, "MKT_SHELL_SEARCH_SHOT");

    check(mkt_shell_set_search_text(&scan_state, "A Book 0"),
          "search text with many results is set");
    check(scan_state.books.count == (size_t)synthetic_count,
          "search text matches every synthetic book");
    check(mkt_shell_set_filter(&scan_state, MKT_FILTER_YEAR, 2000),
          "year filter is set");
    run(ui, &scan_state, 4);
    check(scan_state.books.count == 12 &&
          mkt_book_query_filter_count(&scan_state.query) == 1,
          "year filter combines with the active search text");
    check(scan_state.browser_state == MKT_LIBRARY_BROWSER_BOOKS &&
          scan_state.built_books > 0,
          "filtered results render the books browser");
    write_shot(ui, sw, "MKT_SHELL_FILTERED_SHOT");

    long long author_id = 0;
    for (size_t i = 0; i < scan_state.search_options.authors.count; i++) {
        if (strcmp(scan_state.search_options.authors.items[i].label, "أنس ضياف") == 0) {
            author_id = scan_state.search_options.authors.items[i].id;
        }
    }
    check(author_id > 0, "search options include the edited author");
    check(mkt_shell_clear_library_query(&scan_state), "clear all resets the query");
    check(!mkt_book_query_is_active(&scan_state.query) &&
          scan_state.books.count == (size_t)(2 + synthetic_count) &&
          scan_state.library_sort == MKT_LIBRARY_SORT_TITLE,
          "clear all restores every book and the previous sort");
    check(mkt_shell_set_filter(&scan_state, MKT_FILTER_AUTHOR, author_id),
          "author filter is set");
    run(ui, &scan_state, 4);
    check(scan_state.books.count == 1 && scan_state.books.items[0].id == shell_book_id,
          "author filter selects the book with that author");
    check(mkt_shell_set_country_filter(&scan_state, "No Such Country"),
          "country filter is set");
    run(ui, &scan_state, 4);
    check(scan_state.books.count == 0 &&
          scan_state.browser_state == MKT_LIBRARY_BROWSER_NO_RESULTS &&
          scan_state.built_books == 0,
          "combined filters with no matches show the no-results state");
    write_shot(ui, sw, "MKT_SHELL_NO_RESULTS_SHOT");

    check(!mkt_shell_set_filter(&scan_state, MKT_FILTER_FORMAT, 4) &&
          !mkt_shell_set_filter(&scan_state, MKT_FILTER_YEAR, 10000) &&
          !mkt_shell_set_filter(&scan_state, MKT_FILTER_CATEGORY, -2),
          "invalid filter values are rejected");
    check(mkt_shell_clear_library_query(&scan_state),
          "clear all after the author and country filters");
    run(ui, &scan_state, 4);
    check(scan_state.books.count == (size_t)(2 + synthetic_count) &&
          scan_state.browser_state == MKT_LIBRARY_BROWSER_IDLE,
          "clearing filters leaves the search section idle");

    /* Arabic text in the search field renders with a shaped preview. */
    check(mkt_shell_set_search_text(&scan_state, "كتاب تجريبي"),
          "Arabic search text is set through the shell API");
    run(ui, &scan_state, 4);
    check(scan_state.query.text[0] != '\0' && scan_state.books.count == 1 &&
          scan_state.books.items[0].id == shell_book_id,
          "Arabic search text matches the Arabic title");
    write_shot(ui, sw, "MKT_SHELL_ARABIC_SEARCH_SHOT");
    check(mkt_shell_clear_library_query(&scan_state),
          "clear all after the Arabic search text");
    run(ui, &scan_state, 4);

    /* Typing Arabic into the shaped search field: the input hook edits the
     * buffer and Enter applies the query. */
    check(scan_state.search_field_id != 0, "search field canvas was drawn");
    cui_request_component_focus(ui, (cui_id)scan_state.search_field_id);
    run(ui, &scan_state, 2);
    cui_input_text(ui, "كتاب تجريبي");
    run(ui, &scan_state, 1);
    check(strcmp(scan_state.search_text, "كتاب تجريبي") == 0,
          "typed Arabic text enters the search buffer in order");
    cui_input_key(ui, CUI_KEY_ENTER, true, 0);
    run(ui, &scan_state, 1);
    cui_input_key(ui, CUI_KEY_ENTER, false, 0);
    run(ui, &scan_state, 2);
    check(strcmp(scan_state.query.text, "كتاب تجريبي") == 0 &&
          scan_state.books.count == 1 && scan_state.books.items[0].id == shell_book_id,
          "Enter applies the Arabic search text");
    cui_input_key(ui, CUI_KEY_BACKSPACE, true, 0);
    run(ui, &scan_state, 1);
    cui_input_key(ui, CUI_KEY_BACKSPACE, false, 0);
    run(ui, &scan_state, 2);
    check(strcmp(scan_state.search_text, "كتاب تجريب") == 0,
          "Backspace removes one character from the search buffer");
    write_shot(ui, sw, "MKT_SHELL_ARABIC_TYPED_SHOT");
    tap_key(ui, &scan_state, CUI_KEY_TAB);
    check(mkt_shell_clear_library_query(&scan_state),
          "clear all after typing the Arabic search text");
    run(ui, &scan_state, 4);
    cui_scroll_to(ui, "library-scroll", 0.0f);
    run(ui, &scan_state, 2);

    /* T14: shortcuts act on the focused library book and open the same
     * dialogs as the context menu and details actions. */
    long long shortcut_id = scan_state.books.items[0].id;
    scan_state.focused_book_id = shortcut_id;
    tap_shortcut(ui, &scan_state, CUI_KEY_C, CUI_MOD_PRIMARY);
    check(scan_state.clipboard_book_id == shortcut_id && !scan_state.clipboard_cut &&
          scan_state.message[0] != '\0',
          "Ctrl+C copies the focused book and shows a message");
    tap_shortcut(ui, &scan_state, CUI_KEY_X, CUI_MOD_PRIMARY);
    check(scan_state.clipboard_book_id == shortcut_id && scan_state.clipboard_cut,
          "Ctrl+X cuts the focused book");
    tap_shortcut(ui, &scan_state, CUI_KEY_M, CUI_MOD_PRIMARY);
    check(scan_state.dialog == MKT_DIALOG_MOVE_BOOK &&
          scan_state.move_book_id == shortcut_id,
          "Ctrl+M opens the Move Book dialog for the focused book");
    run(ui, &scan_state, 2);
    write_shot(ui, sw, "MKT_SHELL_MOVE_SHOT");
    tap_key(ui, &scan_state, CUI_KEY_ESCAPE);
    check(scan_state.dialog == MKT_DIALOG_NONE, "Escape closes the Move Book dialog");
    tap_key(ui, &scan_state, CUI_KEY_DELETE);
    check(scan_state.dialog == MKT_DIALOG_REMOVE_BOOK &&
          scan_state.action_book_id == shortcut_id &&
          !scan_state.action_from_details,
          "Delete opens the remove confirmation for the focused book");
    run(ui, &scan_state, 2);
    write_shot(ui, sw, "MKT_SHELL_REMOVE_SHOT");
    tap_key(ui, &scan_state, CUI_KEY_ESCAPE);
    check(scan_state.dialog == MKT_DIALOG_NONE && scan_state.action_book_id == 0,
          "cancelling a menu remove returns to the library");
    tap_shortcut(ui, &scan_state, CUI_KEY_DELETE, CUI_MOD_SHIFT);
    check(scan_state.dialog == MKT_DIALOG_DELETE_BOOK_FILE &&
          scan_state.action_book_id == shortcut_id,
          "Shift+Delete opens the delete-file confirmation");
    tap_key(ui, &scan_state, CUI_KEY_ESCAPE);
    check(scan_state.dialog == MKT_DIALOG_NONE, "cancelling delete file returns to the library");
    scan_state.focused_book_id = shell_book_id;
    tap_shortcut(ui, &scan_state, CUI_KEY_F2, 0);
    check(scan_state.dialog == MKT_DIALOG_EDIT_METADATA && scan_state.details_loaded,
          "F2 opens the metadata editor for the focused book");
    tap_key(ui, &scan_state, CUI_KEY_ESCAPE);
    tap_key(ui, &scan_state, CUI_KEY_ESCAPE);
    check(scan_state.dialog == MKT_DIALOG_NONE,
          "closing the metadata editor returns to the library");
    scan_state.clipboard_book_id = 0;
    scan_state.clipboard_cut = false;
    scan_state.focused_book_id = 0;
    scan_state.message[0] = '\0';

    /* A tall viewport lets the screenshots show the cards, toolbar, and
     * browser together. The stale message from the earlier failure checks is
     * cleared so only T12 content is visible. */
    cui_set_viewport(ui, 1000, 1800, 1);
    scan_state.message[0] = '\0';
    scan_state.message_error = false;
    run(ui, &scan_state, 2);

    scan_state.page = MKT_PAGE_LIBRARY;
    cui_scroll_to(ui, "library-scroll", 0.0f);
    run(ui, &scan_state, 4);
    check(scan_state.browser_state == MKT_LIBRARY_BROWSER_IDLE && scan_state.built_books == 0,
          "library shows only the search section without a query");
    size_t compact_built = scan_state.built_books;
    check(compact_built == 0,
          "no library rows are built without a query");
    cui_scroll_to(ui, "library-scroll", 100000.0f);
    run(ui, &scan_state, 4);
    check(scan_state.built_books == compact_built,
          "scrolling the page does not build extra library rows");
    cui_scroll_to(ui, "library-scroll", 0.0f);
    run(ui, &scan_state, 2);
    write_shot(ui, sw, "MKT_SHELL_LIBRARY_SHOT");
    cui_scroll_to(ui, "library-scroll", 100000.0f);
    run(ui, &scan_state, 2);
    cui_scroll_to(ui, "library-scroll", 0.0f);

    /* Category fixture: main categories with a sub-category and books spread
     * across the root, main categories, and the sub-category. */
    mkt_dir_create("test_shell_tmp/board_root");
    mkt_dir_create("test_shell_tmp/board_root/MainA");
    mkt_dir_create("test_shell_tmp/board_root/MainA/SubA");
    mkt_dir_create("test_shell_tmp/board_root/MainB");
    mkt_dir_create("test_shell_tmp/board_root/MainC");
    remove("test_shell_tmp/board.db");
    remove("test_shell_tmp/board.db-wal");
    remove("test_shell_tmp/board.db-shm");
    mkt_db board_db;
    check(mkt_db_open(&board_db, "test_shell_tmp/board.db") == MKT_OK,
          "open board test database");
    check(mkt_migrate(&board_db, "test_shell_tmp/board_backups") == MKT_OK,
          "migrate board test database");
    check(mkt_library_set_root(&board_db, "test_shell_tmp/board_root") == MKT_OK,
          "set board test root");
    mkt_shell_state board_state;
    mkt_shell_state_init(&board_state, &board_db, NULL);
    check(board_state.cats.count == 4 &&
          category_id_by_rel(&board_state, "MainA") > 0 &&
          category_id_by_rel(&board_state, "MainA/SubA") > 0 &&
          category_id_by_rel(&board_state, "MainB") > 0 &&
          category_id_by_rel(&board_state, "MainC") > 0,
          "category test categories are discovered");
    check(insert_category_books(&board_db, 0, "rootbook", 2) == 2 &&
          insert_category_books(&board_db, category_id_by_rel(&board_state, "MainA"),
                                "maina", 7) == 7 &&
          insert_category_books(&board_db, category_id_by_rel(&board_state, "MainA/SubA"),
                                "suba", 4) == 4 &&
          insert_category_books(&board_db, category_id_by_rel(&board_state, "MainB"),
                                "mainb", 6) == 6 &&
          insert_category_books(&board_db, category_id_by_rel(&board_state, "MainC"),
                                "mainc", 3) == 3,
          "category test books are inserted");
    mkt_shell_refresh_library(&board_state);
    check(board_state.cat_counts_count == board_state.cats.count + 1 &&
          board_state.cat_counts[0] == 2 &&
          category_count_by_rel(&board_state, "MainA") == 11 &&
          category_count_by_rel(&board_state, "MainA/SubA") == 4 &&
          category_count_by_rel(&board_state, "MainB") == 6 &&
          category_count_by_rel(&board_state, "MainC") == 3,
          "category counts include sub-categories and uncategorized books");
    check(mkt_shell_set_search_text(&board_state, "MainB") &&
          board_state.books.count == 6 &&
          board_state.cat_counts[0] == 2 &&
          category_count_by_rel(&board_state, "MainA") == 11 &&
          category_count_by_rel(&board_state, "MainB") == 6,
          "category counts keep whole-library totals while searching");
    check(mkt_shell_set_search_text(&board_state, "") &&
          board_state.books.count == 22,
          "clearing the search restores every category book");
    /* Categories page: Grid and List views with a persisted view preference.
     * The grid keeps whole-library category counts while a Library search is
     * active. */
    board_state.page = MKT_PAGE_CATEGORIES;
    cui_set_viewport(ui, 1000, 1800, 1);
    check(mkt_shell_set_categories_view(&board_state, MKT_CATEGORIES_VIEW_GRID),
          "categories grid view is selected for the category checks");
    run(ui, &board_state, 4);
    size_t main_cats = main_category_count(&board_state);
    check(board_state.built_books == 0 && main_cats == 3 &&
          board_state.built_categories == main_cats + 1,
          "categories grid builds one tile per main category plus Uncategorized");
    write_shot(ui, sw, "MKT_SHELL_CATEGORIES_GRID_SHOT");
    check(mkt_shell_set_search_text(&board_state, "MainC") &&
          board_state.books.count == 3,
          "library search narrows the Library result set");
    run(ui, &board_state, 4);
    check(board_state.built_books == 0 &&
          board_state.built_categories == main_cats + 1 &&
          category_count_by_rel(&board_state, "MainA") == 11,
          "categories grid keeps whole-library counts while a Library search is active");
    check(mkt_shell_set_search_text(&board_state, "") &&
          board_state.books.count == 22,
          "clearing the Library search restores the whole catalogue");
    run(ui, &board_state, 2);
    {
        /* Category card context menu: Open, New sub-category, Rename, Delete. */
        long long ctx_main_a = category_id_by_rel(&board_state, "MainA");
        long long ctx_main_b = category_id_by_rel(&board_state, "MainB");
        char ctx_tile[64];
        snprintf(ctx_tile, sizeof ctx_tile, "category-tile-%lld", ctx_main_a);
        check(right_click_component(ui, &board_state, ctx_tile),
              "right-clicking a category card opens its context menu");
        cui_input_mouse_move(ui, 2.0f, 2.0f);
        run(ui, &board_state, 2);
        write_shot(ui, sw, "MKT_SHELL_CATEGORY_CONTEXT_MENU_SHOT");
        check(board_state.dialog == MKT_DIALOG_NONE &&
              board_state.page == MKT_PAGE_CATEGORIES &&
              !board_state.category_page_open,
              "opening the category context menu does not navigate or open a dialog");
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_ENTER);
        check(board_state.dialog == MKT_DIALOG_NEW_CATEGORY &&
              board_state.selected_id == ctx_main_a && board_state.dialog_inside,
              "the category context menu opens New sub-category for that card");
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);
        check(board_state.dialog == MKT_DIALOG_NONE,
              "Escape closes the New sub-category dialog");

        check(right_click_component(ui, &board_state, ctx_tile),
              "the category card opens its context menu again");
        cui_input_mouse_move(ui, 2.0f, 2.0f);
        run(ui, &board_state, 2);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_ENTER);
        check(board_state.dialog == MKT_DIALOG_RENAME_CATEGORY &&
              board_state.selected_id == ctx_main_a &&
              strcmp(board_state.dialog_input, "MainA") == 0,
              "the category context menu opens Rename for that card");
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);

        check(right_click_component(ui, &board_state, ctx_tile),
              "the category card opens its context menu for Delete");
        cui_input_mouse_move(ui, 2.0f, 2.0f);
        run(ui, &board_state, 2);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_ENTER);
        check(board_state.dialog == MKT_DIALOG_DELETE_CATEGORY &&
              board_state.selected_id == ctx_main_a,
              "the category context menu opens Delete for that card");
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);

        snprintf(ctx_tile, sizeof ctx_tile, "category-tile-%lld", ctx_main_b);
        check(right_click_component(ui, &board_state, ctx_tile),
              "the MainB category card opens its context menu");
        cui_input_mouse_move(ui, 2.0f, 2.0f);
        run(ui, &board_state, 2);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_ENTER);
        check(board_state.page == MKT_PAGE_CATEGORIES &&
              board_state.category_page_open &&
              board_state.category_page_id == ctx_main_b &&
              board_state.category_books.count == 6,
              "Open category in the context menu navigates to that category's page");
        mkt_shell_close_category_page(&board_state);
        board_state.page = MKT_PAGE_CATEGORIES;
        run(ui, &board_state, 2);

        /* Uncategorized is not a folder: Rename/Delete are disabled and New
         * Category creates at the library root. */
        check(right_click_component(ui, &board_state, "category-tile-0"),
              "the Uncategorized card opens its context menu");
        cui_input_mouse_move(ui, 2.0f, 2.0f);
        run(ui, &board_state, 2);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_ENTER);
        check(board_state.dialog == MKT_DIALOG_NONE,
              "Rename is disabled for the Uncategorized card");
        check(right_click_component(ui, &board_state, "category-tile-0"),
              "the Uncategorized card opens its context menu again");
        cui_input_mouse_move(ui, 2.0f, 2.0f);
        run(ui, &board_state, 2);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_ENTER);
        check(board_state.dialog == MKT_DIALOG_NEW_CATEGORY &&
              board_state.selected_id == 0 && !board_state.dialog_inside,
              "New Category on the Uncategorized card creates at the library root");
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);
        check(board_state.dialog == MKT_DIALOG_NONE,
              "Escape closes the New Category dialog");
    }
    {
        long long click_main = category_id_by_rel(&board_state, "MainA");
        long long click_sub = category_id_by_rel(&board_state, "MainA/SubA");
        char tile_id[64];
        snprintf(tile_id, sizeof tile_id, "category-tile-%lld", click_main);
        check(click_component(ui, &board_state, tile_id),
              "the MainA category card is clickable");
        check(board_state.page == MKT_PAGE_CATEGORIES &&
              board_state.category_page_open &&
              board_state.category_page_id == click_main &&
              board_state.category_books.count == 11,
              "clicking a category card opens that category's page in Categories");
        check(board_state.built_categories == 1,
              "the category page shows its direct sub-categories as tiles");
        write_shot(ui, sw, "MKT_SHELL_CATEGORIES_CATEGORY_SHOT");
        /* Sub-category cards expose the same context menu as main cards. */
        snprintf(tile_id, sizeof tile_id, "category-tile-%lld", click_sub);
        check(right_click_component(ui, &board_state, tile_id),
              "a sub-category card opens its context menu");
        cui_input_mouse_move(ui, 2.0f, 2.0f);
        run(ui, &board_state, 2);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_ENTER);
        check(board_state.dialog == MKT_DIALOG_NEW_CATEGORY &&
              board_state.selected_id == click_sub &&
              board_state.dialog_inside &&
              board_state.category_page_open &&
              board_state.category_page_id == click_main,
              "the sub-category context menu opens New sub-category for that sub-category");
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);
        check(board_state.dialog == MKT_DIALOG_NONE,
              "Escape closes the sub-category New sub-category dialog");
        snprintf(tile_id, sizeof tile_id, "category-tile-%lld", click_sub);
        check(click_component(ui, &board_state, tile_id),
              "the SubA sub-category card is clickable");
        check(board_state.category_page_id == click_sub &&
              board_state.category_books.count == 4,
              "clicking a sub-category tile opens that sub-category's page");
        mkt_shell_close_category_page(&board_state);
        board_state.page = MKT_PAGE_CATEGORIES;
        run(ui, &board_state, 2);
    }
    check(mkt_shell_set_categories_view(&board_state, MKT_CATEGORIES_VIEW_LIST),
          "categories list view is selected");
    run(ui, &board_state, 4);
    check(board_state.built_books == 0 &&
          board_state.built_categories == board_state.cats.count + 1,
          "categories list builds the tree with every category and Uncategorized");
    check(cui_get_rect(ui, cui_make_id(ui, mkt_tr(MKT_S_CATEGORIES_NEW))).w <= 0.0f &&
          cui_get_rect(ui, cui_make_id(ui, mkt_tr(MKT_S_CATEGORIES_RENAME))).w <= 0.0f &&
          cui_get_rect(ui, cui_make_id(ui, mkt_tr(MKT_S_CATEGORIES_DELETE))).w <= 0.0f &&
          cui_get_rect(ui, cui_make_id(ui, mkt_tr(MKT_S_CATEGORY_OPEN))).w <= 0.0f,
          "the Categories page action card is removed");
    write_shot(ui, sw, "MKT_SHELL_CATEGORIES_PAGE_SHOT");
    {
        /* Categories List tree nodes expose the same context menu as cards,
         * including nested sub-categories and Uncategorized. */
        long long list_main_a = category_id_by_rel(&board_state, "MainA");
        long long list_main_b = category_id_by_rel(&board_state, "MainB");
        long long list_sub_a = category_id_by_rel(&board_state, "MainA/SubA");
        check(right_click_id(ui, &board_state,
                             category_tree_node_id(ui, 0, list_main_b)),
              "right-clicking a categories list node opens its context menu");
        cui_input_mouse_move(ui, 2.0f, 2.0f);
        run(ui, &board_state, 2);
        write_shot(ui, sw, "MKT_SHELL_CATEGORY_LIST_CONTEXT_MENU_SHOT");
        check(board_state.dialog == MKT_DIALOG_NONE &&
              board_state.page == MKT_PAGE_CATEGORIES &&
              !board_state.category_page_open,
              "opening the list node context menu does not navigate or open a dialog");
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_ENTER);
        check(board_state.page == MKT_PAGE_CATEGORIES &&
              board_state.category_page_open &&
              board_state.category_page_id == list_main_b &&
              board_state.category_books.count == 6,
              "Open category in a list node context menu navigates to that category's page");
        mkt_shell_close_category_page(&board_state);
        board_state.page = MKT_PAGE_CATEGORIES;
        run(ui, &board_state, 2);

        check(right_click_id(ui, &board_state,
                             category_tree_node_id(ui, 0, list_main_a)),
              "the MainA list node opens its context menu");
        cui_input_mouse_move(ui, 2.0f, 2.0f);
        run(ui, &board_state, 2);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_ENTER);
        check(board_state.dialog == MKT_DIALOG_NEW_CATEGORY &&
              board_state.selected_id == list_main_a && board_state.dialog_inside,
              "the list node context menu opens New sub-category for that category");
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);
        check(board_state.dialog == MKT_DIALOG_NONE,
              "Escape closes the list node New sub-category dialog");

        check(right_click_id(ui, &board_state,
                             category_tree_node_id(ui, 0, list_main_a)),
              "the MainA list node opens its context menu again");
        cui_input_mouse_move(ui, 2.0f, 2.0f);
        run(ui, &board_state, 2);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_ENTER);
        check(board_state.dialog == MKT_DIALOG_RENAME_CATEGORY &&
              board_state.selected_id == list_main_a &&
              strcmp(board_state.dialog_input, "MainA") == 0,
              "the list node context menu opens Rename for that category");
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);

        check(right_click_id(ui, &board_state,
                             category_tree_node_id(ui, 0, list_main_a)),
              "the MainA list node opens its context menu for Delete");
        cui_input_mouse_move(ui, 2.0f, 2.0f);
        run(ui, &board_state, 2);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_ENTER);
        check(board_state.dialog == MKT_DIALOG_DELETE_CATEGORY &&
              board_state.selected_id == list_main_a,
              "the list node context menu opens Delete for that category");
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);

        check(right_click_id(ui, &board_state,
                             category_tree_node_id(ui, list_main_a, list_sub_a)),
              "a nested sub-category list node opens its context menu");
        cui_input_mouse_move(ui, 2.0f, 2.0f);
        run(ui, &board_state, 2);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_ENTER);
        check(board_state.dialog == MKT_DIALOG_NEW_CATEGORY &&
              board_state.selected_id == list_sub_a && board_state.dialog_inside,
              "the nested list node context menu opens New sub-category for that sub-category");
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);

        check(right_click_id(ui, &board_state, category_tree_node_id(ui, 0, 0)),
              "the Uncategorized list node opens its context menu");
        cui_input_mouse_move(ui, 2.0f, 2.0f);
        run(ui, &board_state, 2);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_ENTER);
        check(board_state.dialog == MKT_DIALOG_NONE,
              "Rename is disabled for the Uncategorized list node");
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);
        check(right_click_id(ui, &board_state, category_tree_node_id(ui, 0, 0)),
              "the Uncategorized list node opens its context menu again");
        cui_input_mouse_move(ui, 2.0f, 2.0f);
        run(ui, &board_state, 2);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_DOWN);
        tap_key(ui, &board_state, CUI_KEY_ENTER);
        check(board_state.dialog == MKT_DIALOG_NEW_CATEGORY &&
              board_state.selected_id == 0 && !board_state.dialog_inside,
              "New Category on the Uncategorized list node creates at the library root");
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);
        tap_key(ui, &board_state, CUI_KEY_ESCAPE);
        check(board_state.dialog == MKT_DIALOG_NONE,
              "Escape closes the list node New Category dialog");
    }
    board_state.page = MKT_PAGE_LIBRARY;
    run(ui, &board_state, 4);
    check(board_state.browser_state == MKT_LIBRARY_BROWSER_IDLE &&
          board_state.built_books == 0,
          "library shows only the search section for the category test books");
    run(ui, &board_state, 2);

    /* Category page: all books in one folder, with sub-categories on top. */
    long long main_a = category_id_by_rel(&board_state, "MainA");
    long long sub_a = category_id_by_rel(&board_state, "MainA/SubA");
    mkt_shell_open_category_page(&board_state, main_a);
    run(ui, &board_state, 4);
    check(board_state.category_page_open && board_state.category_page_id == main_a &&
          board_state.category_books.count == 11 &&
          board_state.browser_state == MKT_LIBRARY_BROWSER_BOOKS &&
          board_state.built_books > 0,
          "category page includes books in the category and its sub-categories");
    check(board_state.category_book_order != NULL,
          "category page sorts its books");
    write_shot(ui, sw, "MKT_SHELL_CATEGORY_PAGE_SHOT");

    /* Category page search: filters only the open category and its
     * sub-categories, independently of the Library search. */
    check(board_state.category_search_field_active &&
          board_state.category_search_field_id != 0,
          "the category page draws its own search field");
    check(mkt_shell_set_category_search_text(&board_state, "suba"),
          "category search text is set through the shell API");
    run(ui, &board_state, 4);
    check(board_state.category_page_total == 11 &&
          board_state.category_books.count == 4 &&
          board_state.built_books > 0 &&
          board_state.browser_state == MKT_LIBRARY_BROWSER_BOOKS,
          "category search narrows the page to matching books in the category and sub-categories");
    check(board_state.query.text[0] == '\0' && board_state.books.count == 22,
          "category search leaves the Library search and results unchanged");
    write_shot(ui, sw, "MKT_SHELL_CATEGORY_SEARCH_SHOT");
    check(mkt_shell_set_category_search_text(&board_state, "Suba 03") &&
          board_state.category_books.count == 1 &&
          strcmp(board_state.category_books.items[0].filename, "suba-03.epub") == 0,
          "category search matches multiple tokens case-insensitively");
    check(mkt_shell_set_category_search_text(&board_state, "no-such-book") &&
          board_state.category_books.count == 0,
          "category search with no matches empties the list");
    run(ui, &board_state, 4);
    check(board_state.browser_state == MKT_LIBRARY_BROWSER_NO_RESULTS &&
          board_state.built_books == 0,
          "category search with no matches shows the no-results state");
    check(mkt_shell_set_category_search_text(&board_state, "") &&
          board_state.category_books.count == 11 &&
          board_state.category_page_total == 11,
          "clearing the category search restores every category book");
    run(ui, &board_state, 4);

    /* Typing edits the category search buffer only; Enter applies it. */
    cui_request_component_focus(ui, (cui_id)board_state.category_search_field_id);
    run(ui, &board_state, 2);
    cui_input_text(ui, "maina 05");
    run(ui, &board_state, 1);
    check(strcmp(board_state.category_search_text, "maina 05") == 0 &&
          strcmp(board_state.search_text, "") == 0,
          "typing edits the category search buffer only");
    cui_input_key(ui, CUI_KEY_ENTER, true, 0);
    run(ui, &board_state, 1);
    cui_input_key(ui, CUI_KEY_ENTER, false, 0);
    run(ui, &board_state, 2);
    check(board_state.category_books.count == 1 &&
          strcmp(board_state.category_books.items[0].filename, "maina-05.epub") == 0,
          "Enter applies the category search text");
    tap_key(ui, &board_state, CUI_KEY_TAB);
    check(mkt_shell_set_category_search_text(&board_state, "suba"),
          "category search text is set again before the independence check");
    check(mkt_shell_set_search_text(&board_state, "MainB") &&
          board_state.books.count == 6 && board_state.category_books.count == 4,
          "Library search stays independent while a category search is active");
    check(mkt_shell_set_search_text(&board_state, "") &&
          board_state.books.count == 22 && board_state.category_books.count == 4,
          "clearing the Library search leaves the category search results unchanged");

    mkt_shell_open_category_page(&board_state, sub_a);
    run(ui, &board_state, 4);
    check(board_state.category_page_id == sub_a && board_state.category_books.count == 4 &&
          board_state.category_search_text[0] == '\0' &&
          board_state.category_page_total == 4,
          "sub-category page loads its books and starts with an empty search");
    check(mkt_shell_set_category_search_text(&board_state, "03") &&
          board_state.category_books.count == 1 &&
          strcmp(board_state.category_books.items[0].filename, "suba-03.epub") == 0,
          "sub-category search filters only the books of that sub-category");
    run(ui, &board_state, 2);
    mkt_shell_open_category_page(&board_state, 0);
    run(ui, &board_state, 4);
    check(board_state.category_books.count == 2 && board_state.built_categories == 0 &&
          board_state.category_search_text[0] == '\0',
          "root category page loads root books, shows no main-category tiles, and clears the search");
    mkt_shell_close_category_page(&board_state);
    run(ui, &board_state, 2);
    check(!board_state.category_page_open && board_state.category_books.count == 0 &&
          board_state.category_page_total == 0 && board_state.category_search_text[0] == '\0',
          "closing the category page clears its books and search");
    mkt_shell_state_free(&board_state);
    mkt_db_close(&board_db);
    remove("test_shell_tmp/board.db");
    remove("test_shell_tmp/board.db-wal");
    remove("test_shell_tmp/board.db-shm");
    remove("test_shell_tmp/board_root/MainA/SubA");
    remove("test_shell_tmp/board_root/MainA");
    remove("test_shell_tmp/board_root/MainB");
    remove("test_shell_tmp/board_root/MainC");
    remove("test_shell_tmp/board_root");

    check(mkt_shell_set_categories_view(&scan_state, MKT_CATEGORIES_VIEW_LIST),
          "categories list view is saved before the restart check");
    cui_set_viewport(ui, 1000, 700, 1);
    run(ui, &scan_state, 2);

    mkt_shell_state_free(&scan_state);

    /* An older saved "board" preference falls back to the Grid view. */
    check(mkt_settings_set(&db, "categories_view", "board") == MKT_OK,
          "a legacy board preference is written");
    mkt_shell_state legacy_view;
    mkt_shell_state_init(&legacy_view, &db, NULL);
    check(legacy_view.categories_view == MKT_CATEGORIES_VIEW_GRID,
          "a legacy saved board view falls back to Grid");
    mkt_shell_state_free(&legacy_view);
    check(mkt_settings_set(&db, "categories_view", "list") == MKT_OK,
          "the list preference is restored before the restart check");

    /* The saved Categories view is loaded on the next start and renders. */
    mkt_shell_state restarted;
    mkt_shell_state_init(&restarted, &db, NULL);
    check(restarted.categories_view == MKT_CATEGORIES_VIEW_LIST,
          "the selected categories view persists after restart");
    check(restarted.scan_job == NULL, "no scan starts without a worker database path");
    check(restarted.books.count == (size_t)(2 + synthetic_count),
          "the restarted shell reloads every book");
    run(ui, &restarted, 4);
    check(restarted.browser_state == MKT_LIBRARY_BROWSER_IDLE &&
          restarted.built_books == 0,
          "the Library shows only the search section after restart");
    restarted.page = MKT_PAGE_CATEGORIES;
    run(ui, &restarted, 4);
    check(restarted.built_books == 0 &&
          restarted.built_categories == restarted.cats.count + 1,
          "the saved categories list view renders category tree nodes after restart");
    restarted.page = MKT_PAGE_LIBRARY;
    run(ui, &restarted, 2);

    /* Error state: a failed book list shows the error view; refresh recovers.
     * A separate migrated store with its books table removed exercises the
     * real storage error path while keeping a valid root and categories. */
    mkt_db broken;
    check(mkt_db_open(&broken, "test_shell_tmp/broken.db") == MKT_OK,
          "open an uninitialized database as a broken library store");
    restarted.db = &broken;
    check(!mkt_shell_set_categories_view(&restarted, MKT_CATEGORIES_VIEW_LIST) &&
          restarted.categories_view == MKT_CATEGORIES_VIEW_LIST &&
          restarted.message[0] != '\0' && restarted.message_error,
          "a failed categories view save reports an error and still switches");
    restarted.db = &db;
    restarted.message[0] = '\0';
    restarted.message_error = false;
    check(mkt_migrate(&broken, "test_shell_tmp/backups") == MKT_OK &&
          mkt_library_set_root(&broken, "test_shell_tmp/root") == MKT_OK &&
          mkt_db_exec(&broken, "DROP TABLE books") == MKT_OK,
          "build a valid library store whose books table is missing");
    restarted.db = &broken;
    mkt_shell_refresh_library(&restarted);
    run(ui, &restarted, 3);
    check(restarted.book_load_failed &&
          restarted.browser_state == MKT_LIBRARY_BROWSER_ERROR && restarted.built_books == 0,
          "a failed book list shows the error state");
    cui_scroll_to(ui, "library-scroll", 100000.0f);
    run(ui, &restarted, 2);
    write_shot(ui, sw, "MKT_SHELL_ERROR_SHOT");
    cui_scroll_to(ui, "library-scroll", 0.0f);
    restarted.db = &db;
    mkt_shell_refresh_library(&restarted);
    run(ui, &restarted, 4);
    check(!restarted.book_load_failed &&
          restarted.browser_state == MKT_LIBRARY_BROWSER_IDLE &&
          restarted.built_books == 0,
          "refresh recovers from the error state");
    mkt_db_close(&broken);
    remove("test_shell_tmp/broken.db");
    mkt_shell_state_free(&restarted);

    /* Empty state on a valid root with no books. */
    mkt_shell_state empty_state;
    memset(&empty_state, 0, sizeof empty_state);
    empty_state.page = MKT_PAGE_LIBRARY;
    empty_state.has_root = true;
    empty_state.root_valid = true;
    empty_state.db = &db;
    snprintf(empty_state.root, sizeof empty_state.root, "test_shell_tmp/root");
    cui_scroll_to(ui, "library-scroll", 100000.0f);
    run(ui, &empty_state, 3);
    check(empty_state.browser_state == MKT_LIBRARY_BROWSER_EMPTY &&
          empty_state.built_books == 0,
          "an empty library shows the empty state");
    write_shot(ui, sw, "MKT_SHELL_EMPTY_SHOT");
    mkt_shell_state_free(&empty_state);
    remove("test_shell_tmp/root/second.docx");
    mkt_db_close(&db);

    /* T11: app metadata survives closing and reopening the database. */
    mkt_db reopened;
    check(mkt_db_open(&reopened, "test_shell_tmp/ui.db") == MKT_OK,
          "reopen shell test database");
    mkt_book_details persisted;
    check(mkt_repo_books_get_details(&reopened, shell_book_id, &persisted) == MKT_OK &&
          strcmp(persisted.title, "كتاب تجريبي") == 0 &&
          persisted.pub_year == 1984 &&
          strcmp(persisted.publisher, "دار النشر") == 0 &&
          strcmp(persisted.country, "Algeria") == 0 &&
          strcmp(persisted.language, "العربية") == 0 &&
          strcmp(persisted.identifiers, "ISBN-SHELL") == 0 &&
          strcmp(persisted.description, "وصف الكتاب باللغة العربية.") == 0 &&
          persisted.author_count == 1 &&
          strcmp(persisted.authors[0], "أنس ضياف") == 0,
          "app metadata persists after reopening the database");
    mkt_book_details_free(&persisted);
    mkt_db_close(&reopened);
    remove("test_shell_tmp/root/book.pdf");
    remove("test_shell_tmp/ui.db");
    remove("test_shell_tmp/ui.db-wal");
    remove("test_shell_tmp/ui.db-shm");
    remove("test_shell_tmp/root");
    remove("test_shell_tmp");
#endif

    cui_destroy(ui);
    cui_sw_destroy(sw);

    if (g_failures == 0) printf("test_shell: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
