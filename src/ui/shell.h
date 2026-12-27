#ifndef MKT_UI_SHELL_H
#define MKT_UI_SHELL_H

#include "app/config.h"
#include "library/import_job.h"
#include "library/importer.h"
#include "library/scan_job.h"
#include "library/scanner.h"
#include "library/watcher.h"
#include "search/search.h"
#include "storage/db.h"
#include "storage/repo_books.h"
#include "storage/repo_categories.h"
#include "storage/repo_tags.h"
#include "storage/repo_collections.h"
#include "storage/repo_reading.h"
#include "storage/repo_notes.h"
#include "storage/repo_search.h"
#include "ui/cover_cache.h"
#include "ui/reader_palette.h"
#include <cui/cui.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct cui_ctx cui_ctx;

typedef enum mkt_page {
    MKT_PAGE_LIBRARY = 0,
    MKT_PAGE_CATEGORIES,
    MKT_PAGE_COLLECTIONS,
    MKT_PAGE_READING_LIST,
    MKT_PAGE_CURRENTLY_READING,
    MKT_PAGE_TAGS,
    MKT_PAGE_AUTHORS,
    MKT_PAGE_PUBLISHERS,
    MKT_PAGE_COUNTRIES,
    MKT_PAGE_YEARS,
    MKT_PAGE_SETTINGS,
    MKT_PAGE_ABOUT,
    MKT_PAGE_MISSING,
    MKT_PAGE_DUPLICATES,
    MKT_PAGE_BOOK,
    MKT_PAGE_COUNT
} mkt_page;

#define MKT_PAGE_BOOK_DETAILS MKT_PAGE_BOOK

typedef enum mkt_dialog_kind {
    MKT_DIALOG_NONE = 0,
    MKT_DIALOG_NEW_CATEGORY,
    MKT_DIALOG_RENAME_CATEGORY,
    MKT_DIALOG_DELETE_CATEGORY,
    MKT_DIALOG_IMPORT_CONFLICT,
    MKT_DIALOG_BOOK_CONFLICT,
    MKT_DIALOG_REMOVE_BOOK,
    MKT_DIALOG_MISSING_PROMPT,
    MKT_DIALOG_FIRST_RUN,
    MKT_DIALOG_NEW_COLLECTION,
    MKT_DIALOG_RENAME_COLLECTION,
    MKT_DIALOG_DELETE_COLLECTION,
    MKT_DIALOG_NEW_READING_LIST,
    MKT_DIALOG_RENAME_READING_LIST,
    MKT_DIALOG_DELETE_READING_LIST,
    MKT_DIALOG_DELETE_BOOK_FILE,
    MKT_DIALOG_BOOK_DETAILS,
    MKT_DIALOG_EDIT_METADATA,
    MKT_DIALOG_MOVE_BOOK,
    MKT_DIALOG_NEW_TAG,
    MKT_DIALOG_RENAME_TAG,
    MKT_DIALOG_DELETE_TAG,
    MKT_DIALOG_NOTE_EDIT
} mkt_dialog_kind;

/* Categories page presentation. The selected view is saved in the settings
 * table under "categories_view"; sorting is in-memory. */
typedef enum mkt_categories_view {
    MKT_CATEGORIES_VIEW_GRID = 0, /* folder tiles with book counts (default) */
    MKT_CATEGORIES_VIEW_LIST,     /* folder tree with book counts */
    MKT_CATEGORIES_VIEW_COUNT
} mkt_categories_view;

typedef enum mkt_library_sort {
    MKT_LIBRARY_SORT_TITLE = 0,
    MKT_LIBRARY_SORT_AUTHOR,
    MKT_LIBRARY_SORT_YEAR,
    MKT_LIBRARY_SORT_ADDED,
    MKT_LIBRARY_SORT_FILENAME,
    MKT_LIBRARY_SORT_RELEVANCE, /* T13: keeps the search repository order */
    MKT_LIBRARY_SORT_COUNT
} mkt_library_sort;

/* What the library page drew in its book browser area this frame. */
typedef enum mkt_library_browser_state {
    MKT_LIBRARY_BROWSER_NONE = 0, /* no valid root, or another page */
    MKT_LIBRARY_BROWSER_LOADING,
    MKT_LIBRARY_BROWSER_EMPTY,
    MKT_LIBRARY_BROWSER_ERROR,
    MKT_LIBRARY_BROWSER_BOOKS,
    MKT_LIBRARY_BROWSER_NO_RESULTS, /* search or filters matched no books */
    MKT_LIBRARY_BROWSER_IDLE       /* search section only; no query is active */
} mkt_library_browser_state;

/* One combined filter field, for programmatic changes and tests. */
typedef enum mkt_filter_field {
    MKT_FILTER_CATEGORY = 0, /* 0 any, -1 uncategorized, >0 category id */
    MKT_FILTER_AUTHOR,       /* author id, 0 any */
    MKT_FILTER_PUBLISHER,    /* publisher id, 0 any */
    MKT_FILTER_TAG,          /* tag id, 0 any */
    MKT_FILTER_COLLECTION,   /* collection id, 0 any */
    MKT_FILTER_FORMAT,       /* -1 any, 0 pdf, 1 doc, 2 docx, 3 epub */
    MKT_FILTER_YEAR,         /* 0 any, else 1..9999 */
    MKT_FILTER_READING_STATUS, /* mkt_reading_status_filter */
    MKT_FILTER_PROGRESS,     /* mkt_progress_filter */
    MKT_FILTER_COUNT
} mkt_filter_field;

/* One file waiting to be imported, with the user's clash decision. */
typedef struct mkt_import_item {
    char path[1024];
    int conflict; /* mkt_import_conflict */
} mkt_import_item;

typedef struct mkt_shell_state {
    mkt_page page;
    mkt_page book_return_page;
    bool drawer_open; /* narrow layout only */
    mkt_db *db;
    char db_path[1200]; /* database file for the scan worker connection */
    mkt_scan_job *scan_job;
    mkt_fs_watcher *watcher;
    char watcher_root[1024];
    mkt_scan_report scan_report;
    bool has_scan_report;
    bool scan_finished;
    mkt_error scan_result;
    double scan_start_seconds; /* wall-clock start time of the current or last scan */
    double scan_elapsed_seconds; /* wall-clock duration of the last finished scan */
    bool scan_has_elapsed; /* true after a scan has finished at least once */
    bool scan_errors_open; /* scan errors dialog */
    mkt_scan_error_list scan_errors;
    size_t scan_last_revision; /* last scan revision applied to the UI */
    double last_scan_ui_refresh; /* wall-clock time of last incremental UI refresh */
    mkt_import_job *import_job;
    mkt_import_report import_report;
    bool has_import_report;
    char import_dest[1024]; /* category rel path; "" means the root */
    int import_mode;        /* mkt_import_mode: 0 copy, 1 move */
    mkt_import_item *import_queue; /* files waiting for a clash decision or the job */
    size_t import_queue_count;
    size_t import_queue_pos;
    char import_queue_dest[1024];
    int import_queue_mode;
    char conflict_filename[256]; /* name clash dialog text */
    char conflict_dest[1024];
    long long clipboard_book_id; /* 0 means the clipboard is empty */
    bool clipboard_cut;          /* true: paste moves the file; false: copy */
    long long focused_book_id;   /* last focused or clicked book in the library */
    long long last_clicked_book_id; /* for double-click detection */
    double last_click_time;
    long long action_book_id;    /* target of a remove/delete confirmation */
    bool action_from_details;    /* cancel returns to the book details dialog */
    long long move_book_id;      /* book shown in the Move Book destination dialog */
    int move_dest_index;         /* selected destination for Move/Paste Here */
    bool book_op_active;         /* filesystem op waiting for a clash decision */
    long long book_op_id;
    char book_op_source_rel[1024];
    char book_op_dest_rel[1024];
    int book_op_mode;            /* mkt_import_mode */
    char root[1024];
    bool has_root;
    bool root_valid;
    mkt_category_list cats;
    bool *expanded; /* one flag per category in cats */
    size_t expanded_count;
    long long selected_id; /* 0 means no category (Uncategorized) */
    mkt_book_list books;   /* displayed books: query results or the whole library */
    size_t *cat_counts;    /* all indexed books per category incl. sub-categories:
                              0 root (uncategorized), i+1 cats[i] */
    size_t cat_counts_count;
    size_t total_books;
    size_t missing_books;
    size_t format_counts[4]; /* pdf, doc, docx, epub */
    bool book_load_failed;   /* the book list query failed for the last refresh */
    /* T13: search and combined filters. books holds the displayed result set
     * (all visible books when no query is active); stats_* keep whole-library
     * totals for the dashboard while a query is active. */
    char search_text[MKT_SEARCH_TEXT_CAP]; /* search field buffer, debounced into query.text */
    uint32_t search_field_id;  /* CUI canvas id of the shaped search field */
    bool search_field_active;  /* the search canvas was drawn in the last frame */
    bool search_field_dirty;   /* typed text changed search_text this frame */
    bool search_field_submit;  /* Enter was pressed in the search field */
    size_t search_cursor;      /* byte offset of the search cursor */
    size_t search_anchor;      /* selection start (equal to cursor when none) */
    double search_edit_time;   /* cui_time of the last edit to search_text */
    bool search_pending;       /* search_text differs from query.text and waits for debounce */
    mkt_book_query query;      /* applied text and active filters */
    mkt_search_info search_info; /* method used by the last executed query */
    bool search_failed;        /* the last search or filtered load failed */
    mkt_search_options search_options; /* filter choices loaded on refresh */
    bool search_options_loaded;
    size_t stats_total_books;
    size_t stats_missing_books;
    bool missing_prompt_shown;
    size_t stats_format_counts[4];
    size_t stats_root_count;
    mkt_categories_view categories_view; /* persisted as "categories_view" */
    bool category_books_grid; /* category page books shown as grid */
    int category_group_by; /* 0 none, 1 sub-category, 2 collection */
    mkt_library_sort library_sort;
    bool library_sort_ascending;
    mkt_library_sort sort_before_search;
    bool sort_asc_before_search;
    bool has_sort_before_search;
    size_t *book_order;      /* sorted permutation of indices into books */
    /* Category page opened from the Categories page or through the shell API. */
    bool category_page_open;
    long long category_page_id; /* 0 = books directly in the library root */
    mkt_book_list category_books; /* books shown on the category page (filtered by its search) */
    size_t *category_book_order;  /* sorted indices into category_books */
    size_t category_page_total;   /* books in the open category before its search filter */
    /* Tags page. */
    mkt_tag_list tags;             /* all tags, ordered by name */
    long long selected_tag_id;     /* tag whose books are being browsed (0 = list) */
    mkt_book_list tag_books;       /* books shown for the selected tag */
    size_t *tag_book_order;       /* sorted indices into tag_books */
    size_t tag_page_total;        /* books for the selected tag before filtering */
    long long tag_dialog_id;      /* target tag for rename/delete */
    /* Collections page. */
    mkt_collection_list collections; /* all collections, ordered by name */
    long long selected_collection_id; /* collection whose books are being browsed (0 = list) */
    mkt_book_list collection_books;   /* books shown for the selected collection */
    size_t *collection_book_order;   /* sorted indices into collection_books */
    size_t collection_page_total;    /* books for the selected collection before filtering */
    long long collection_dialog_id;  /* target collection for rename/delete */
    char collection_dialog_input[256]; /* name input for new/rename */
    /* Reading lists page. */
    mkt_reading_list_list reading_lists;
    long long selected_reading_list_id;
        mkt_book_list reading_list_books;
    size_t *reading_list_book_order;
    mkt_book_list currently_reading_books;
    size_t *currently_reading_book_order;
    mkt_book_list browse_books;
    size_t *browse_book_order;
    char browse_title[256];
    bool browse_showing_books;
    char entity_search[128];
    int theme_mode;
    int accent_index;
    bool follow_system_theme;
    int reader_palette_id;
    char font_en[128]; /* selected English UI font family, "" = system default */
    char font_ar[128]; /* selected Arabic UI font family, "" = system default */
    /* Font download progress (T38). */
    bool font_download_active;
    float font_download_progress;
    bool font_download_failed;
    char font_download_family[128];
    int font_download_lang; /* 0 English, 1 Arabic */
    char font_download_path[2048];
    char font_download_url[2048];
    bool font_download_done;
    bool font_download_success;
#ifdef _WIN32
    void *font_download_thread; /* HANDLE */
#endif
    int font_size; /* UI font size percentage, 100 = default */
    long long last_category_click_id;
    double last_category_click_time;
    bool category_subcats_open;
    int ui_language; /* 0 English, 1 Arabic */
    bool first_run_prompt;
    int first_run_lang;
    int first_run_theme;
    size_t reading_list_page_total;
    long long reading_list_dialog_id;
    char reading_list_dialog_input[256];
    uint32_t reading_list_name_field_id;
    bool reading_list_name_field_active;
    bool reading_list_name_field_dirty;
    bool reading_list_name_field_submit;
    size_t reading_list_name_cursor;
    size_t reading_list_name_anchor;
    uint32_t collection_name_field_id;
    bool collection_name_field_active;
    bool collection_name_field_dirty;
    bool collection_name_field_submit;
    size_t collection_name_cursor;
    size_t collection_name_anchor;
    /* Missing files page. */
    mkt_book_list missing_books_list;
    bool *missing_selected;
    size_t missing_selected_count;
    size_t missing_selected_cap;
    mkt_book_list duplicate_books_list;
    unsigned long long *duplicate_sizes;
    unsigned long long *duplicate_hashes;
    size_t duplicate_hash_count;
    bool duplicates_dirty;
    long long last_clicked_tag_id; /* for double-click navigation */
    double last_tag_click_time;
    /* Tag name input (shaped, like the library search field). */
    uint32_t tag_name_field_id;
    bool tag_name_field_active;
    bool tag_name_field_dirty;
    bool tag_name_field_submit;
    size_t tag_name_cursor;
    size_t tag_name_anchor;
    /* Category page search: filters only the open category/sub-category, and
     * is independent of the Library search fields above. */
    char category_search_text[MKT_SEARCH_TEXT_CAP];
    uint32_t category_search_field_id;
    bool category_search_field_active;
    bool category_search_field_dirty;
    bool category_search_field_submit;
    size_t category_search_cursor;
    size_t category_search_anchor;
    double category_search_edit_time;
    bool category_search_pending;
    mkt_library_browser_state browser_state; /* last rendered browser state */
    size_t built_books;      /* book rows built in the last rendered frame */
    size_t built_categories; /* category tiles/nodes built in the last frame */
    mkt_cover_cache cover_cache; /* cover textures for cards and details */
    mkt_book_details details; /* loaded book for the details dialog */
    bool details_loaded;
        /* Note editor buffers. */
    long long note_edit_id;
    char note_edit_title[256];
    char note_edit_body[4096];
    char note_edit_page[16];
    char note_edit_chapter[256];
    char note_edit_position[256];
    /* Reading progress buffers for the details dialog. */
    char progress_page[16];
    char progress_total_pages[16];
    char progress_percent[16];
    char progress_chapter[256];
    int progress_kind_index;
    /* Metadata editor buffers, filled when the editor opens. */
    char edit_title[256];
    char edit_authors[700];
    char edit_publisher[256];
    char edit_year[16];
    char edit_country[128];
    char edit_language[64];
    char edit_identifiers[512];
    char edit_description[2048];
    /* Shaped-value fields: -1 shows shaped static text for RTL values, otherwise
     * the index of the field being edited. The generation gives each edit
     * activation a fresh text-field state (focus and undo start clean). */
    int edit_active_field;
    unsigned edit_generation;
    mkt_dialog_kind dialog;
    char dialog_input[256];
    char dialog_error[512];
    bool dialog_inside;
    char message[512];
    bool message_error;
} mkt_shell_state;

/* Prepare shell state and load the saved library root and categories.
 * Starts the folder watcher, and starts a scan when a root and db_path are
 * available. db_path is the database file the scan worker opens (may be NULL
 * in tests). */
void mkt_shell_state_init(mkt_shell_state *state, mkt_db *db, const char *db_path);
void mkt_shell_state_free(mkt_shell_state *state);

/* Reload root flag, folder tree, and category rows from disk and database. */
void mkt_shell_refresh_library(mkt_shell_state *state);

/* Load a book and open its details dialog. Returns false when the book cannot
 * be loaded. */
cui_texture mkt_ui_load_logo(cui_ctx *ui);
bool mkt_shell_open_book_details(mkt_shell_state *state, long long book_id);

/* Fill the metadata editor from the loaded book details and open it.
 * Returns false when no details are loaded. */
bool mkt_shell_open_metadata_edit(mkt_shell_state *state);

/* Validate, save, and return to the book details view. Metadata is written to
 * the app database only; the document file is not changed. Returns true on
 * success; on failure the editor stays open with a translated error. */
bool mkt_shell_save_metadata_edit(mkt_shell_state *state);

/* Load the Arabic fallback font once for this CUI context. */
void mkt_ui_init_fonts(cui_ctx *ui);

/* Apply the user-selected UI fonts (if cached) on top of the system fallback. */
void mkt_ui_apply_fonts(cui_ctx *ui, const mkt_shell_state *state);

/* Select the Categories page view and persist it in the settings table under
 * "categories_view". The in-memory view changes even when saving fails;
 * returns false when the preference could not be saved (state->message holds
 * the translated error). */
bool mkt_shell_set_categories_view(mkt_shell_state *state, mkt_categories_view view);

/* Change the category page "Group by" choice and persist it. Values: 0 none,
 * 1 sub-category, 2 collection. */
bool mkt_shell_set_category_group_by(mkt_shell_state *state, int group_by);

/* Change the in-memory sort field and direction and rebuild the book order.
 * Returns false for an unknown field. */
bool mkt_shell_set_library_sort(mkt_shell_state *state, mkt_library_sort field, bool ascending);

/* Open the category page for a category id (0 = books in the library root).
 * Loads every book directly in that folder. */
void mkt_shell_open_category_page(mkt_shell_state *state, long long category_id);

/* Close the category page and return to the Library page. */
void mkt_shell_close_category_page(mkt_shell_state *state);

/* Set or clear the category page's own search text ("" clears it). Filters the
 * books of the open category/sub-category by title, filename, author,
 * publisher, year, or format. Independent of the Library search. Returns false
 * for invalid input. */
bool mkt_shell_set_category_search_text(mkt_shell_state *state, const char *text);

/* The book at a position in the current sort order, or NULL when out of range. */
const mkt_book_list_item *mkt_shell_book_in_order(const mkt_shell_state *state, size_t position);

/* T13: set the search text immediately (skipping the debounce wait), rerun the
 * library query, and reorder results. Entering a text query switches the sort
 * to Relevance; clearing it restores the previous sort. Returns false for
 * invalid input. */
bool mkt_shell_set_search_text(mkt_shell_state *state, const char *text);

/* Change one combined filter value and rerun the query. Value meanings are
 * documented on mkt_filter_field. Returns false for an invalid field/value. */
bool mkt_shell_set_filter(mkt_shell_state *state, mkt_filter_field field, long long value);

/* Set or clear the country filter ("" clears it) and rerun the query. */
bool mkt_shell_set_country_filter(mkt_shell_state *state, const char *country);

/* Clear search text, all filters, and restore the pre-search sort. */
bool mkt_shell_clear_library_query(mkt_shell_state *state);

/* Draw the sidebar and the current page. */
void mkt_shell_render(cui_ctx *ui, mkt_shell_state *state, const mkt_config *cfg);

#endif /* MKT_UI_SHELL_H */
