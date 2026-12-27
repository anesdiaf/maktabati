#include "ui/shell.h"

#include "app/log.h"
#include "library/book_ops.h"
#include "library/category_fs.h"
#include "library/cover_store.h"
#include "library/library_root.h"
#include "platform/data_dir.h"
#include "platform/http_download.h"
#include "platform/shell_ops.h"
#include "storage/repo_settings.h"
#include "ui/book_card.h"
#include "ui/font_catalog.h"
#include "ui/strings.h"

#include <cui/cui.h>
#include <time.h>
#include <cui/cui_app.h>
/* Access CUI internals to capture the default font handles at startup. */
#include "../../build/_deps/cui-src/src/cui_internal.h"
/* Clear fallbacks helper added to vendored CUI. */
extern void cui_font_clear_fallbacks(cui_ctx *ui, cui_font font);

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MKT_SIDEBAR_WIDTH 240.0f
#define MKT_NARROW_WIDTH 760.0f
#define MKT_SETTINGS_KEY_CATEGORIES_VIEW "categories_view"
#define MKT_SETTINGS_KEY_CATEGORY_GROUP_BY "category_group_by"
#define MKT_SETTINGS_KEY_THEME "theme"
#define MKT_SETTINGS_KEY_ACCENT "accent"
#define MKT_SETTINGS_KEY_FOLLOW_SYSTEM "follow_system"
#define MKT_SETTINGS_KEY_READER_PALETTE "reader_palette"
#define MKT_SETTINGS_KEY_UI_LANGUAGE "ui_language"
#define MKT_SETTINGS_KEY_FONT_EN "font_en"
#define MKT_SETTINGS_KEY_FONT_AR "font_ar"
#define MKT_SETTINGS_KEY_FONT_SIZE "font_size"

static const mkt_string_id g_page_labels[MKT_PAGE_COUNT] = {
    [MKT_PAGE_LIBRARY] = MKT_S_NAV_LIBRARY,
    [MKT_PAGE_CATEGORIES] = MKT_S_NAV_CATEGORIES,
    [MKT_PAGE_COLLECTIONS] = MKT_S_NAV_COLLECTIONS,
    [MKT_PAGE_READING_LIST] = MKT_S_NAV_READING_LIST,
    [MKT_PAGE_CURRENTLY_READING] = MKT_S_NAV_CURRENTLY_READING,
    [MKT_PAGE_TAGS] = MKT_S_NAV_TAGS,
    [MKT_PAGE_AUTHORS] = MKT_S_NAV_AUTHORS,
    [MKT_PAGE_PUBLISHERS] = MKT_S_NAV_PUBLISHERS,
    [MKT_PAGE_SETTINGS] = MKT_S_NAV_SETTINGS,
    [MKT_PAGE_ABOUT] = MKT_S_NAV_ABOUT,
    [MKT_PAGE_MISSING] = MKT_S_NAV_MISSING,
    [MKT_PAGE_DUPLICATES] = MKT_S_NAV_DUPLICATES,
    [MKT_PAGE_COUNTRIES] = MKT_S_NAV_COUNTRIES,
    [MKT_PAGE_YEARS] = MKT_S_NAV_YEARS,
    [MKT_PAGE_BOOK] = MKT_S_BOOK_DETAILS_TITLE
};

static const char *const g_page_icons[MKT_PAGE_COUNT] = {
    [MKT_PAGE_LIBRARY] = CUI_ICON_LAYERS,
    [MKT_PAGE_CATEGORIES] = CUI_ICON_FOLDER,
    [MKT_PAGE_COLLECTIONS] = CUI_ICON_BOOKMARK,
    [MKT_PAGE_READING_LIST] = CUI_ICON_LIST,
    [MKT_PAGE_CURRENTLY_READING] = CUI_ICON_CLOCK,
    [MKT_PAGE_TAGS] = CUI_ICON_TAG,
    [MKT_PAGE_AUTHORS] = CUI_ICON_USER,
    [MKT_PAGE_PUBLISHERS] = CUI_ICON_BUILDING_2,
    [MKT_PAGE_SETTINGS] = CUI_ICON_SETTINGS,
    [MKT_PAGE_ABOUT] = CUI_ICON_INFO,
    [MKT_PAGE_MISSING] = CUI_ICON_TRIANGLE_ALERT,
    [MKT_PAGE_DUPLICATES] = CUI_ICON_COPY,
    [MKT_PAGE_COUNTRIES] = CUI_ICON_GLOBE,
    [MKT_PAGE_YEARS] = CUI_ICON_CALENDAR,
    [MKT_PAGE_BOOK] = CUI_ICON_FILE
};

/* ------------------------------------------------------------------------ */
/* State                                                                     */
/* ------------------------------------------------------------------------ */

static void start_scan(mkt_shell_state *state);

static void stop_scan_job(mkt_shell_state *state) {
    if (state->scan_job) {
        mkt_scan_job_cancel(state->scan_job);
        mkt_scan_job_free(state->scan_job);
        state->scan_job = NULL;
    }
}

static void stop_import_job(mkt_shell_state *state) {
    if (state->import_job) {
        mkt_import_job_cancel(state->import_job);
        mkt_import_job_free(state->import_job);
        state->import_job = NULL;
    }
}

static void stop_watcher(mkt_shell_state *state) {
    if (state->watcher) {
        mkt_fs_watcher_free(state->watcher);
        state->watcher = NULL;
    }
    state->watcher_root[0] = '\0';
}

/* Keep one watcher on the current valid library root. */
static void sync_watcher(mkt_shell_state *state) {
    bool want = state->db && state->has_root && state->root_valid && state->root[0] != '\0';
    if (state->watcher && (!want || strcmp(state->watcher_root, state->root) != 0)) {
        stop_watcher(state);
    }
    if (want && !state->watcher) {
        state->watcher = mkt_fs_watcher_start(state->root);
        if (state->watcher) snprintf(state->watcher_root, sizeof state->watcher_root, "%s", state->root);
    }
}

static void category_page_clear_books(mkt_shell_state *state);

static void category_counts_clear(mkt_shell_state *state) {
    free(state->cat_counts);
    state->cat_counts = NULL;
    state->cat_counts_count = 0;
}

static void clear_import_queue(mkt_shell_state *state) {
    free(state->import_queue);
    state->import_queue = NULL;
    state->import_queue_count = 0;
    state->import_queue_pos = 0;
}

void mkt_shell_state_free(mkt_shell_state *state) {
    if (!state) return;
    stop_import_job(state);
    stop_scan_job(state);
    stop_watcher(state);
    clear_import_queue(state);
    mkt_book_details_free(&state->details);
    state->details_loaded = false;
    mkt_search_options_free(&state->search_options);
    state->search_options_loaded = false;
    mkt_book_list_free(&state->books);
    category_page_clear_books(state);
    free(state->book_order);
    state->book_order = NULL;
    category_counts_clear(state);
    mkt_category_list_free(&state->cats);
    mkt_tag_list_free(&state->tags);
    mkt_book_list_free(&state->tag_books);
    mkt_collection_list_free(&state->collections);
    mkt_book_list_free(&state->collection_books);
    free(state->collection_book_order);
    state->collection_book_order = NULL;
    mkt_reading_list_list_free(&state->reading_lists);
    mkt_book_list_free(&state->reading_list_books);
    free(state->reading_list_book_order);
    state->reading_list_book_order = NULL;
    mkt_book_list_free(&state->currently_reading_books);
    mkt_book_list_free(&state->duplicate_books_list);
    free(state->duplicate_sizes);
    free(state->duplicate_hashes);
    state->duplicate_sizes = NULL;
    state->duplicate_hashes = NULL;
    state->duplicate_hash_count = 0;
    state->duplicates_dirty = true;
    free(state->currently_reading_book_order);
    state->currently_reading_book_order = NULL;
    mkt_book_list_free(&state->browse_books);
    free(state->browse_book_order);
    state->browse_book_order = NULL;
    mkt_book_list_free(&state->missing_books_list);
    free(state->missing_selected);
    state->missing_selected = NULL;
    state->missing_selected_count = 0;
    state->missing_selected_cap = 0;
    mkt_book_list_free(&state->duplicate_books_list);
    free(state->duplicate_sizes);
    free(state->duplicate_hashes);
    state->duplicate_sizes = NULL;
    state->duplicate_hashes = NULL;
    state->duplicate_hash_count = 0;
    state->duplicates_dirty = true;
    free(state->tag_book_order);
    state->tag_book_order = NULL;
    free(state->expanded);
    state->expanded = NULL;
    state->expanded_count = 0;
}

static void set_message(mkt_shell_state *state, bool is_error, const char *text);
#ifdef _WIN32
static void font_dl_progress(void *user, double frac);
static DWORD WINAPI font_download_worker(LPVOID arg);
#endif

static int format_index(const char *format) {
    if (!format) return 0;
    if (format[0] == 'd' && format[1] == 'o' && format[2] == 'c') {
        return format[3] == 'x' ? 2 : 1;
    }
    if (format[0] == 'e') return 3;
    return 0;
}

static const char *categories_view_setting(mkt_categories_view view) {
    switch (view) {
    case MKT_CATEGORIES_VIEW_LIST: return "list";
    case MKT_CATEGORIES_VIEW_GRID:
    default: return "grid";
    }
}

static mkt_categories_view parse_categories_view(const char *value) {
    if (value && strcmp(value, "list") == 0) return MKT_CATEGORIES_VIEW_LIST;
    /* Missing, unknown, or legacy "board" values fall back to Grid. */
    return MKT_CATEGORIES_VIEW_GRID;
}

/* Case-insensitive comparison for ASCII text; other bytes compare by value. */
static int compare_nocase(const char *a, const char *b) {
    const unsigned char *x = (const unsigned char *)(a ? a : "");
    const unsigned char *y = (const unsigned char *)(b ? b : "");
    for (;;) {
        int ca = *x, cb = *y;
        if (ca >= 'A' && ca <= 'Z') ca += 'a' - 'A';
        if (cb >= 'A' && cb <= 'Z') cb += 'a' - 'A';
        if (ca != cb) return ca < cb ? -1 : 1;
        if (ca == 0) return 0;
        x++;
        y++;
    }
}

static const char *book_title_text(const mkt_book_list_item *book) {
    return book->title[0] ? book->title : book->filename;
}

/* True when the search text contains at least one searchable token. */
static bool text_has_tokens(const char *text) {
    if (!text || text[0] == '\0') return false;
    mkt_search_token tokens[MKT_SEARCH_MAX_TOKENS];
    return mkt_search_tokenize(text, tokens, MKT_SEARCH_MAX_TOKENS) > 0;
}

/* True when book ia comes before ib in the current sort order. Unknown values
 * (no author, no year, no added time) always sort last; ties keep the
 * database's natural order so sorting is deterministic. */
static bool book_order_precedes(const mkt_shell_state *state, const mkt_book_list *books,
                                size_t ia, size_t ib) {
    const mkt_book_list_item *a = &books->items[ia];
    const mkt_book_list_item *b = &books->items[ib];
    int cmp = 0;
    switch (state->library_sort) {
    case MKT_LIBRARY_SORT_AUTHOR: {
        bool ax = a->author[0] != '\0', bx = b->author[0] != '\0';
        if (ax != bx) return ax;
        if (ax) cmp = compare_nocase(a->author, b->author);
        break;
    }
    case MKT_LIBRARY_SORT_YEAR: {
        bool ax = a->pub_year > 0, bx = b->pub_year > 0;
        if (ax != bx) return ax;
        if (ax && a->pub_year != b->pub_year) cmp = a->pub_year < b->pub_year ? -1 : 1;
        break;
    }
    case MKT_LIBRARY_SORT_ADDED: {
        bool ax = a->added_at[0] != '\0', bx = b->added_at[0] != '\0';
        if (ax != bx) return ax;
        if (ax) cmp = strcmp(a->added_at, b->added_at);
        break;
    }
    case MKT_LIBRARY_SORT_FILENAME:
        cmp = compare_nocase(a->filename, b->filename);
        break;
    case MKT_LIBRARY_SORT_RELEVANCE:
        /* Results already arrive in relevance order from the repository. */
        break;
    case MKT_LIBRARY_SORT_TITLE:
    default:
        cmp = compare_nocase(book_title_text(a), book_title_text(b));
        break;
    }
    if (cmp != 0) return state->library_sort_ascending ? cmp < 0 : cmp > 0;
    return ia < ib;
}

/* Bottom-up merge sort of the index permutation; books itself is never
 * reordered, so the permutation always refers to the original book order. */
static void sort_book_order(const mkt_shell_state *state, const mkt_book_list *books,
                            size_t *order) {
    size_t n = books->count;
    if (!order) return;
    for (size_t i = 0; i < n; i++) order[i] = i;
    if (state->library_sort == MKT_LIBRARY_SORT_RELEVANCE) {
        if (!state->library_sort_ascending) {
            for (size_t i = 0; i < n / 2; i++) {
                size_t tmp = order[i];
                order[i] = order[n - 1 - i];
                order[n - 1 - i] = tmp;
            }
        }
        return;
    }
    if (n < 2) return;
    size_t *tmp = malloc(n * sizeof *tmp);
    if (!tmp) return;
    for (size_t width = 1; width < n; width *= 2) {
        for (size_t left = 0; left < n; left += 2 * width) {
            size_t mid = left + width < n ? left + width : n;
            size_t right = left + 2 * width < n ? left + 2 * width : n;
            size_t a = left, b = mid, k = left;
            while (a < mid && b < right) {
                if (book_order_precedes(state, books, order[a], order[b])) {
                    tmp[k++] = order[a++];
                } else {
                    tmp[k++] = order[b++];
                }
            }
            while (a < mid) tmp[k++] = order[a++];
            while (b < right) tmp[k++] = order[b++];
        }
        memcpy(order, tmp, n * sizeof *tmp);
        if (width > n / 2) break;
    }
    free(tmp);
}

static void rebuild_book_order(mkt_shell_state *state) {
    if (!state->book_order) return;
    sort_book_order(state, &state->books, state->book_order);
}

/* Build a sorted index permutation for any book list. */
static void build_book_order(const mkt_shell_state *state, const mkt_book_list *books,
                             size_t **order_out) {
    free(*order_out);
    *order_out = NULL;
    if (books->count == 0) return;
    size_t *order = malloc(books->count * sizeof *order);
    if (!order) return;
    sort_book_order(state, books, order);
    *order_out = order;
}

static const mkt_book_list_item *ordered_book_in(const mkt_book_list *books, const size_t *order,
                                                 size_t position, size_t *index_out) {
    if (!books || position >= books->count) return NULL;
    size_t index = order ? order[position] : position;
    if (index >= books->count) index = position;
    if (index_out) *index_out = index;
    return &books->items[index];
}

static const mkt_book_list_item *ordered_book(const mkt_shell_state *state, size_t position,
                                              size_t *index_out) {
    if (!state) return NULL;
    return ordered_book_in(&state->books, state->book_order, position, index_out);
}

const mkt_book_list_item *mkt_shell_book_in_order(const mkt_shell_state *state, size_t position) {
    return ordered_book(state, position, NULL);
}

static void category_page_clear_books(mkt_shell_state *state) {
    mkt_book_list_free(&state->category_books);
    memset(&state->category_books, 0, sizeof state->category_books);
    free(state->category_book_order);
    state->category_book_order = NULL;
}

static void rebuild_category_book_order(mkt_shell_state *state) {
    free(state->category_book_order);
    state->category_book_order = NULL;
    size_t n = state->category_books.count;
    if (n == 0) return;
    state->category_book_order = malloc(n * sizeof *state->category_book_order);
    if (state->category_book_order) {
        sort_book_order(state, &state->category_books, state->category_book_order);
    }
}

/* True when cat_id equals ancestor_id or sits below it in the folder tree. */
static bool category_in_subtree(const mkt_shell_state *state, long long cat_id,
                                long long ancestor_id) {
    long long cur = cat_id;
    for (int depth = 0; depth < 64 && cur != 0; depth++) {
        if (cur == ancestor_id) return true;
        const mkt_category *found = NULL;
        for (size_t i = 0; i < state->cats.count; i++) {
            if (state->cats.items[i].id == cur) {
                found = &state->cats.items[i];
                break;
            }
        }
        if (!found) break;
        cur = found->parent_id;
    }
    return false;
}

/* Case-insensitive ASCII substring search; other bytes compare by value. */
static bool text_contains_nocase(const char *haystack, const char *needle) {
    if (!haystack || !needle || needle[0] == '\0') return false;
    size_t nlen = strlen(needle);
    for (const char *p = haystack; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i]) {
            unsigned char a = (unsigned char)p[i];
            unsigned char b = (unsigned char)needle[i];
            if (a >= 'A' && a <= 'Z') a = (unsigned char)(a + ('a' - 'A'));
            if (b >= 'A' && b <= 'Z') b = (unsigned char)(b + ('a' - 'A'));
            if (a != b) break;
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

/* True when every search token appears in the book's title, filename, author,
 * publisher, year, or format. An empty token list matches every book. */
static bool category_book_matches_search(const mkt_book_list_item *book,
                                         const mkt_search_token *tokens, size_t token_count) {
    if (token_count == 0) return true;
    char year[16];
    year[0] = '\0';
    if (book->pub_year > 0) snprintf(year, sizeof year, "%d", book->pub_year);
    const char *fields[6] = {
        book->title, book->filename, book->author, book->publisher, year, book->format
    };
    for (size_t t = 0; t < token_count; t++) {
        bool found = false;
        for (size_t f = 0; f < 6 && !found; f++) {
            if (text_contains_nocase(fields[f], tokens[t].text)) found = true;
        }
        if (!found) return false;
    }
    return true;
}

/* Load all books in category_page_id and in its sub-categories, keeping only
 * the ones that match the category page's own search text. 0 means the
 * library root: books directly in the root (Uncategorized). */
static void category_page_load(mkt_shell_state *state) {
    category_page_clear_books(state);
    state->category_page_total = 0;
    if (!state->db || !state->category_page_open) return;
    mkt_search_token tokens[MKT_SEARCH_MAX_TOKENS];
    size_t token_count = mkt_search_tokenize(state->category_search_text, tokens,
                                             MKT_SEARCH_MAX_TOKENS);
    mkt_book_list all;
    memset(&all, 0, sizeof all);
    if (mkt_repo_books_list_all(state->db, &all) != MKT_OK) return;
    for (size_t i = 0; i < all.count; i++) {
        long long cid = all.items[i].category_id;
        if (state->category_page_id == 0) {
            if (cid != 0) continue;
        } else if (cid == 0 ||
                   !category_in_subtree(state, cid, state->category_page_id)) {
            continue;
        }
        state->category_page_total++;
        if (token_count > 0 &&
            !category_book_matches_search(&all.items[i], tokens, token_count)) {
            continue;
        }
        mkt_book_list *list = &state->category_books;
        if (list->count == list->cap) {
            size_t cap = list->cap ? list->cap * 2 : 16;
            mkt_book_list_item *next = realloc(list->items, cap * sizeof *next);
            if (!next) break;
            list->items = next;
            list->cap = cap;
        }
        list->items[list->count++] = all.items[i];
    }
    mkt_book_list_free(&all);
    rebuild_category_book_order(state);
}

static void category_search_reset(mkt_shell_state *state) {
    state->category_search_text[0] = '\0';
    state->category_search_cursor = 0;
    state->category_search_anchor = 0;
    state->category_search_field_dirty = false;
    state->category_search_field_submit = false;
    state->category_search_pending = false;
    state->category_search_edit_time = 0.0;
}

void mkt_shell_open_category_page(mkt_shell_state *state, long long category_id) {
    if (!state) return;
    state->category_page_open = true;
    state->category_page_id = category_id;
    state->category_subcats_open = false;
    state->focused_book_id = 0;
    state->built_books = 0;
    category_search_reset(state);
    category_page_load(state);
}

void mkt_shell_close_category_page(mkt_shell_state *state) {
    if (!state) return;
    state->category_page_open = false;
    state->category_page_id = 0;
    state->focused_book_id = 0;
    category_search_reset(state);
    category_page_clear_books(state);
    state->category_page_total = 0;
}

bool mkt_shell_set_category_search_text(mkt_shell_state *state, const char *text) {
    if (!state) return false;
    if (!text) text = "";
    if (strlen(text) >= sizeof state->category_search_text) return false;
    snprintf(state->category_search_text, sizeof state->category_search_text, "%s", text);
    state->category_search_cursor = state->category_search_anchor =
        strlen(state->category_search_text);
    state->category_search_field_dirty = false;
    state->category_search_field_submit = false;
    state->category_search_pending = false;
    if (state->category_page_open) category_page_load(state);
    return true;
}

/* Book counts for the categories from the whole indexed catalogue.
 * A category counts its own books plus every book in its sub-categories so
 * the Categories page and the category page agree. Entry 0 is Uncategorized:
 * books directly in the library root only. Counts do not depend on the active
 * search or filters. */
static void rebuild_category_counts(mkt_shell_state *state, const mkt_book_list *all) {
    category_counts_clear(state);
    size_t cols = state->cats.count + 1;
    state->cat_counts = calloc(cols, sizeof *state->cat_counts);
    if (!state->cat_counts) return;
    state->cat_counts_count = cols;
    if (!all) return;
    for (size_t i = 0; i < all->count; i++) {
        long long cur = all->items[i].category_id;
        if (cur == 0) {
            state->cat_counts[0]++;
            continue;
        }
        for (int depth = 0; depth < 64 && cur != 0; depth++) {
            size_t index = state->cats.count;
            for (size_t c = 0; c < state->cats.count; c++) {
                if (state->cats.items[c].id == cur) { index = c; break; }
            }
            if (index == state->cats.count) break;
            state->cat_counts[index + 1]++;
            cur = state->cats.items[index].parent_id;
        }
    }
}

static void view_data_clear(mkt_shell_state *state) {
    free(state->book_order);
    state->book_order = NULL;
    state->total_books = 0;
    state->missing_books = 0;
    memset(state->format_counts, 0, sizeof state->format_counts);
}

/* Rebuild the counts and sort-order array for state->books. books itself is
 * never reordered; book_order is a sorted permutation of its indices. */
static void rebuild_view_data(mkt_shell_state *state) {
    view_data_clear(state);
    size_t count = state->books.count;
    for (size_t i = 0; i < count; i++) {
        const mkt_book_list_item *book = &state->books.items[i];
        state->total_books++;
        if (book->missing) state->missing_books++;
        state->format_counts[format_index(book->format)]++;
    }
    build_book_order(state, &state->books, &state->book_order);
}

/* Re-run the current query (or reload all visible books when it is empty)
 * without reloading categories or library-wide statistics. Used after each
 * debounced search edit and filter change. */
static bool view_query_reload(mkt_shell_state *state) {
    if (!state) return false;
    if (!state->db) return true;
    state->search_failed = false;
    state->book_load_failed = false;
    mkt_book_list next;
    memset(&next, 0, sizeof next);
    bool ok = false;
    if (mkt_book_query_is_active(&state->query)) {
        mkt_search_info info;
        memset(&info, 0, sizeof info);
        mkt_error err = mkt_repo_search_books(state->db, &state->query, &next, &info);
        if (err == MKT_OK) {
            mkt_book_list_free(&state->books);
            state->books = next;
            memset(&next, 0, sizeof next);
            state->search_info = info;
            ok = true;
        } else {
            state->search_failed = true;
            mkt_book_list_free(&state->books);
            MKT_LOG_WARN("Library search failed: %s", mkt_error_name(err));
        }
    } else {
        mkt_error err = mkt_repo_books_list_all(state->db, &next);
        if (err == MKT_OK) {
            mkt_book_list_free(&state->books);
            state->books = next;
            memset(&next, 0, sizeof next);
            memset(&state->search_info, 0, sizeof state->search_info);
            ok = true;
        } else {
            state->book_load_failed = true;
            MKT_LOG_WARN("Book list reload failed: %s", mkt_error_name(err));
        }
    }
    mkt_book_list_free(&next);
    state->built_books = 0;
    rebuild_view_data(state);
    return ok;
}

static bool option_list_has_id(const mkt_filter_option_list *list, long long id) {
    for (size_t i = 0; i < list->count; i++) {
        if (list->items[i].id == id) return true;
    }
    return false;
}

/* Drop filter choices that no longer exist in the refreshed data. */
static void sanitize_query(mkt_shell_state *state) {
    mkt_book_query *q = &state->query;
    if (q->category_id > 0) {
        bool found = false;
        for (size_t i = 0; i < state->cats.count; i++) {
            if (state->cats.items[i].id == q->category_id) found = true;
        }
        if (!found) q->category_id = 0;
    }
    if (q->author_id > 0 && !option_list_has_id(&state->search_options.authors, q->author_id)) {
        q->author_id = 0;
    }
    if (q->publisher_id > 0 &&
        !option_list_has_id(&state->search_options.publishers, q->publisher_id)) {
        q->publisher_id = 0;
    }
    if (q->tag_id > 0 && !option_list_has_id(&state->search_options.tags, q->tag_id)) {
        q->tag_id = 0;
    }
    if (q->collection_id > 0 &&
        !option_list_has_id(&state->search_options.collections, q->collection_id)) {
        q->collection_id = 0;
    }
    if (q->format < -1 || q->format > 3) q->format = -1;
    if (q->year < 0 || q->year > 9999) q->year = 0;
    if (q->reading_status < MKT_READING_STATUS_ANY ||
        q->reading_status >= MKT_READING_STATUS_COUNT) {
        q->reading_status = MKT_READING_STATUS_ANY;
    }
    if (q->progress < MKT_PROGRESS_ANY || q->progress > MKT_PROGRESS_COMPLETE) {
        q->progress = MKT_PROGRESS_ANY;
    }
}

void mkt_shell_refresh_library(mkt_shell_state *state) {
    mkt_cover_cache_mark_dirty(&state->cover_cache);
    state->book_load_failed = false;
    state->search_failed = false;
    state->built_books = 0;
    state->built_categories = 0;
    state->focused_book_id = 0;
    state->browser_state = MKT_LIBRARY_BROWSER_NONE;
    mkt_category_list_free(&state->cats);
    mkt_tag_list_free(&state->tags);
    mkt_book_list_free(&state->tag_books);
    mkt_collection_list_free(&state->collections);
    mkt_book_list_free(&state->collection_books);
    free(state->collection_book_order);
    state->collection_book_order = NULL;
    mkt_reading_list_list_free(&state->reading_lists);
    mkt_book_list_free(&state->reading_list_books);
    free(state->reading_list_book_order);
    state->reading_list_book_order = NULL;
    mkt_book_list_free(&state->currently_reading_books);
    mkt_book_list_free(&state->duplicate_books_list);
    free(state->duplicate_sizes);
    free(state->duplicate_hashes);
    state->duplicate_sizes = NULL;
    state->duplicate_hashes = NULL;
    state->duplicate_hash_count = 0;
    state->duplicates_dirty = true;
    free(state->currently_reading_book_order);
    state->currently_reading_book_order = NULL;
    mkt_book_list_free(&state->browse_books);
    free(state->browse_book_order);
    state->browse_book_order = NULL;
    mkt_book_list_free(&state->missing_books_list);
    free(state->missing_selected);
    state->missing_selected = NULL;
    state->missing_selected_count = 0;
    state->missing_selected_cap = 0;
    mkt_book_list_free(&state->duplicate_books_list);
    free(state->duplicate_sizes);
    free(state->duplicate_hashes);
    state->duplicate_sizes = NULL;
    state->duplicate_hashes = NULL;
    state->duplicate_hash_count = 0;
    state->duplicates_dirty = true;
    free(state->tag_book_order);
    state->tag_book_order = NULL;
    state->selected_tag_id = 0;
    free(state->expanded);
    state->expanded = NULL;
    state->expanded_count = 0;
    mkt_book_list_free(&state->books);
    category_page_clear_books(state);
    view_data_clear(state);
    rebuild_category_counts(state, NULL);
    state->stats_total_books = 0;
    state->stats_missing_books = 0;
    memset(state->stats_format_counts, 0, sizeof state->stats_format_counts);
    state->stats_root_count = 0;
    state->has_root = false;
    state->root_valid = false;
    state->root[0] = '\0';
    if (!state->db) return;

    if (!mkt_library_get_root(state->db, state->root, sizeof state->root)) return;
    state->has_root = true;
    if (mkt_library_validate_root(state->root) != MKT_OK) return;
    state->root_valid = true;

    mkt_error err = mkt_library_refresh_categories(state->db, state->root);
    if (err != MKT_OK) {
        MKT_LOG_WARN("Category refresh failed: %s", mkt_error_name(err));
    }
    if (mkt_repo_categories_list(state->db, &state->cats) == MKT_OK && state->cats.count > 0) {
        state->expanded = calloc(state->cats.count, sizeof *state->expanded);
        if (state->expanded) {
            state->expanded_count = state->cats.count;
            for (size_t i = 0; i < state->cats.count; i++) state->expanded[i] = true;
        }
    }
    (void)mkt_repo_tags_list(state->db, &state->tags);
    (void)mkt_repo_collections_list(state->db, &state->collections);
    (void)mkt_repo_reading_lists_list(state->db, &state->reading_lists);
    bool still_there = false;
    for (size_t i = 0; i < state->cats.count; i++) {
        if (state->cats.items[i].id == state->selected_id) still_there = true;
    }
    if (!still_there) state->selected_id = 0;

    /* Load every visible book for whole-library statistics and for the
     * unfiltered view. When a search/filter query is active, the displayed
     * books below are replaced by the repository's result set. */
    mkt_book_list all;
    memset(&all, 0, sizeof all);
    bool all_ok = mkt_repo_books_list_all(state->db, &all) == MKT_OK;
    if (!all_ok) {
        state->book_load_failed = true;
        MKT_LOG_WARN("Book list load failed for the library page");
    }

    mkt_search_options_free(&state->search_options);
    state->search_options_loaded = false;
    if (all_ok) {
        for (size_t i = 0; i < all.count; i++) {
            const mkt_book_list_item *book = &all.items[i];
            state->stats_total_books++;
            if (book->missing) state->stats_missing_books++;
            state->stats_format_counts[format_index(book->format)]++;
            if (book->category_id == 0) state->stats_root_count++;
        }
        rebuild_category_counts(state, &all);
        if (mkt_repo_search_options(state->db, &state->search_options) == MKT_OK) {
            state->search_options_loaded = true;
        } else {
            mkt_search_options_free(&state->search_options);
        }
        sanitize_query(state);

        bool clipboard_found = false;
        for (size_t i = 0; i < all.count; i++) {
            if (all.items[i].id == state->clipboard_book_id) clipboard_found = true;
        }
        if (!clipboard_found) {
            state->clipboard_book_id = 0;
            state->clipboard_cut = false;
        }
        if (state->details_loaded) {
            bool details_found = false;
            for (size_t i = 0; i < all.count; i++) {
                if (all.items[i].id == state->details.id) details_found = true;
            }
            if (!details_found) {
                mkt_book_details_free(&state->details);
                state->details_loaded = false;
                if (state->page == MKT_PAGE_BOOK) state->page = state->book_return_page ? state->book_return_page : MKT_PAGE_LIBRARY;
            }
        }

        if (mkt_book_query_is_active(&state->query)) {
            mkt_book_list next;
            memset(&next, 0, sizeof next);
            mkt_search_info info;
            memset(&info, 0, sizeof info);
            mkt_error qerr = mkt_repo_search_books(state->db, &state->query, &next, &info);
            if (qerr == MKT_OK) {
                mkt_book_list_free(&state->books);
                state->books = next;
                memset(&next, 0, sizeof next);
                state->search_info = info;
            } else {
                state->search_failed = true;
                MKT_LOG_WARN("Library search failed: %s", mkt_error_name(qerr));
            }
            mkt_book_list_free(&next);
        } else {
            state->books = all;
            memset(&all, 0, sizeof all);
            memset(&state->search_info, 0, sizeof state->search_info);
        }
    }
    mkt_book_list_free(&all);
    if (all_ok) rebuild_view_data(state);
    if (state->category_page_open) {
        bool exists = state->category_page_id == 0;
        for (size_t i = 0; i < state->cats.count; i++) {
            if (state->cats.items[i].id == state->category_page_id) exists = true;
        }
        if (!exists) {
            state->category_page_open = false;
            state->category_page_id = 0;
            category_search_reset(state);
        }
    }
    category_page_load(state);
    sync_watcher(state);
}

#ifdef _WIN32
static CRITICAL_SECTION g_font_dl_lock;
static int g_font_dl_lock_ready = 0;
#endif

/* Captured default (Inter) font handles, set on first mkt_ui_apply_fonts call. */
#define CUI__USER_FONT_BASE 16
static cui_font g_default_body = -1;
static cui_font g_default_medium = -1;
static cui_font g_default_display = -1;
static int g_default_captured = 0;

void mkt_shell_state_init(mkt_shell_state *state, mkt_db *db, const char *db_path) {
    if (!state) return;
    memset(state, 0, sizeof *state);
#ifdef _WIN32
    if (!g_font_dl_lock_ready) { InitializeCriticalSection(&g_font_dl_lock); g_font_dl_lock_ready = 1; }
#endif
    state->edit_active_field = -1;
    state->categories_view = MKT_CATEGORIES_VIEW_GRID;
    state->theme_mode = 0;
    state->accent_index = 0;
    state->follow_system_theme = false;
    state->reader_palette_id = 0;
    state->font_en[0] = '\0';
    state->font_size = 100;
    state->font_ar[0] = '\0';
    state->ui_language = 0;
    state->library_sort = MKT_LIBRARY_SORT_TITLE;
    state->library_sort_ascending = true;
    state->duplicates_dirty = true;
    mkt_book_query_clear(&state->query);
    state->db = db;
    if (db) {
        char value[32];
        bool found = false;
        if (mkt_settings_get(db, MKT_SETTINGS_KEY_CATEGORIES_VIEW, value, sizeof value, &found) ==
                MKT_OK &&
            found) {
            state->categories_view = parse_categories_view(value);
        }
        found = false;
        if (mkt_settings_get(db, MKT_SETTINGS_KEY_CATEGORY_GROUP_BY, value, sizeof value, &found) ==
                MKT_OK && found) {
            int parsed = atoi(value);
            if (parsed >= 0 && parsed <= 2) state->category_group_by = parsed;
        } else {
            found = false;
            if (mkt_settings_get(db, "group_by", value, sizeof value, &found) == MKT_OK && found) {
                int parsed = atoi(value);
                if (parsed >= 0 && parsed <= 2) state->category_group_by = parsed;
            }
        }
        found = false;
        if (mkt_settings_get(db, MKT_SETTINGS_KEY_THEME, value, sizeof value, &found) ==
                MKT_OK && found) {
            state->theme_mode = (strcmp(value, "dark") == 0) ? 1 : 0;
            state->first_run_prompt = false;
    state->first_run_lang = 0;
    state->first_run_theme = 0;
        } else {
            state->first_run_prompt = true;
        }
        found = false;
        if (mkt_settings_get(db, MKT_SETTINGS_KEY_ACCENT, value, sizeof value, &found) ==
                MKT_OK && found) {
            state->accent_index = atoi(value);
            if (state->accent_index < 0 || state->accent_index > 7) state->accent_index = 0;
        }
        found = false;
        if (mkt_settings_get(db, MKT_SETTINGS_KEY_FOLLOW_SYSTEM, value, sizeof value, &found) ==
                MKT_OK && found) {
            state->follow_system_theme = (strcmp(value, "1") == 0);
        }
        found = false;
        if (mkt_settings_get(db, MKT_SETTINGS_KEY_READER_PALETTE, value, sizeof value, &found) ==
                MKT_OK && found) {
            state->reader_palette_id = atoi(value);
            if (!mkt_reader_palette_by_id(state->reader_palette_id))
                state->reader_palette_id = state->theme_mode ? 3 : 0;
        } else {
            state->reader_palette_id = state->theme_mode ? 3 : 0;
        }
        found = false;
        if (mkt_settings_get(db, MKT_SETTINGS_KEY_UI_LANGUAGE, value, sizeof value, &found) ==
                MKT_OK && found) {
            state->ui_language = (strcmp(value, "ar") == 0) ? 1 : 0;
            state->first_run_prompt = false;
    state->first_run_lang = 0;
    state->first_run_theme = 0;
        }
        found = false;
        if (mkt_settings_get(db, MKT_SETTINGS_KEY_FONT_EN, value, sizeof value, &found) ==
                MKT_OK && found) {
            snprintf(state->font_en, sizeof state->font_en, "%s", value);
        } else {
            state->font_en[0] = '\0';
        }
        found = false;
        if (mkt_settings_get(db, MKT_SETTINGS_KEY_FONT_AR, value, sizeof value, &found) ==
                MKT_OK && found) {
            snprintf(state->font_ar, sizeof state->font_ar, "%s", value);
        } else {
            state->font_ar[0] = '\0';
        }
        found = false;
        if (mkt_settings_get(db, MKT_SETTINGS_KEY_FONT_SIZE, value, sizeof value, &found) ==
                MKT_OK && found) {
            int sz = atoi(value);
            if (sz < 50) sz = 50;
            if (sz > 200) sz = 200;
            state->font_size = sz;
        }
    }
    if (db_path) snprintf(state->db_path, sizeof state->db_path, "%s", db_path);
    mkt_shell_refresh_library(state);
    /* Scan the library each time the app starts. */
    if (state->db && state->root_valid && state->db_path[0] != '\0') {
        start_scan(state);
    }
}

void mkt_ui_init_fonts(cui_ctx *ui) {
    /* The embedded fonts have no Arabic glyphs. Add a trusted system font as
     * a fallback so the Arabic brand renders. T24 bundles a proper Arabic UI
     * font. */
    static const char *const candidates[] = {
        "segoeui.ttf", "arial.ttf", "tahoma.ttf"
    };
    for (size_t i = 0; i < sizeof candidates / sizeof candidates[0]; i++) {
        char path[1200];
        if (!mkt_system_font_path(candidates[i], path, sizeof path)) continue;
        cui_font arabic = cui_font_load_file(ui, path);
        if (arabic < 0) continue;
        cui_font_add_fallback(ui, CUI_FONT_BODY, arabic);
        cui_font_add_fallback(ui, CUI_FONT_MEDIUM, arabic);
        cui_font_add_fallback(ui, CUI_FONT_DISPLAY, arabic);
        MKT_LOG_INFO("Arabic fallback font loaded: %s", path);
        return;
    }
    MKT_LOG_WARN("No Arabic fallback font found; Arabic text may not render");
}

/* ------------------------------------------------------------------------ */
/* Library page                                                              */
/* ------------------------------------------------------------------------ */

static void set_message(mkt_shell_state *state, bool is_error, const char *text) {
    snprintf(state->message, sizeof state->message, "%s", text);
    state->message_error = is_error;
}

bool mkt_shell_set_categories_view(mkt_shell_state *state, mkt_categories_view view) {
    if (!state || (int)view < 0 || view >= MKT_CATEGORIES_VIEW_COUNT) return false;
    state->categories_view = view;
    if (!state->db) return true;
    if (mkt_settings_set(state->db, MKT_SETTINGS_KEY_CATEGORIES_VIEW,
                         categories_view_setting(view)) != MKT_OK) {
        MKT_LOG_WARN("Could not save the categories view preference");
        set_message(state, true, mkt_tr(MKT_S_LIBRARY_VIEW_SAVE_FAILED));
        return false;
    }
    return true;
}

bool mkt_shell_set_category_group_by(mkt_shell_state *state, int group_by) {
    if (!state || group_by < 0 || group_by > 2) return false;
    state->category_group_by = group_by;
    if (!state->db) return true;
    char value[16];
    snprintf(value, sizeof value, "%d", group_by);
    if (mkt_settings_set(state->db, MKT_SETTINGS_KEY_CATEGORY_GROUP_BY, value) != MKT_OK) {
        MKT_LOG_WARN("Could not save the category grouping preference");
        set_message(state, true, mkt_tr(MKT_S_LIBRARY_VIEW_SAVE_FAILED));
        return false;
    }
    return true;
}

bool mkt_shell_set_library_sort(mkt_shell_state *state, mkt_library_sort field, bool ascending) {
    if (!state || (int)field < 0 || field >= MKT_LIBRARY_SORT_COUNT) return false;
    if (!state->book_order && state->books.count > 0) {
        state->book_order = malloc(state->books.count * sizeof *state->book_order);
        if (!state->book_order) return false;
    }
    state->library_sort = field;
    state->library_sort_ascending = ascending;
    rebuild_book_order(state);
    rebuild_category_book_order(state);
    return true;
}

/* Apply new search text right away (debounce bypass) and update sorting:
 * entering a text search selects Relevance and remembers the previous sort;
 * clearing the text restores that sort. */
static bool apply_search_text_now(mkt_shell_state *state, const char *text) {
    if (!state || !text) return false;
    if (strlen(text) >= sizeof state->query.text) return false;
    bool had_tokens = text_has_tokens(state->query.text);
    snprintf(state->query.text, sizeof state->query.text, "%s", text);
    bool has_tokens = text_has_tokens(state->query.text);
    if (!had_tokens && has_tokens) {
        if (state->library_sort != MKT_LIBRARY_SORT_RELEVANCE) {
            state->sort_before_search = state->library_sort;
            state->sort_asc_before_search = state->library_sort_ascending;
            state->has_sort_before_search = true;
            state->library_sort = MKT_LIBRARY_SORT_RELEVANCE;
            state->library_sort_ascending = true;
        }
    } else if (had_tokens && !has_tokens) {
        if (state->library_sort == MKT_LIBRARY_SORT_RELEVANCE &&
            state->has_sort_before_search) {
            state->library_sort = state->sort_before_search;
            state->library_sort_ascending = state->sort_asc_before_search;
            state->has_sort_before_search = false;
        }
    }
    state->search_pending = false;
    return view_query_reload(state);
}

bool mkt_shell_set_search_text(mkt_shell_state *state, const char *text) {
    if (!state) return false;
    if (!text) text = "";
    if (strlen(text) >= sizeof state->search_text) return false;
    snprintf(state->search_text, sizeof state->search_text, "%s", text);
    state->search_cursor = state->search_anchor = strlen(state->search_text);
    state->search_field_dirty = false;
    state->search_field_submit = false;
    return apply_search_text_now(state, text);
}

bool mkt_shell_set_filter(mkt_shell_state *state, mkt_filter_field field, long long value) {
    if (!state) return false;
    mkt_book_query *q = &state->query;
    switch (field) {
    case MKT_FILTER_CATEGORY:
        if (value < -1) return false;
        q->category_id = value;
        break;
    case MKT_FILTER_AUTHOR:
        if (value < 0) return false;
        q->author_id = value;
        break;
    case MKT_FILTER_PUBLISHER:
        if (value < 0) return false;
        q->publisher_id = value;
        break;
    case MKT_FILTER_TAG:
        if (value < 0) return false;
        q->tag_id = value;
        break;
    case MKT_FILTER_COLLECTION:
        if (value < 0) return false;
        q->collection_id = value;
        break;
    case MKT_FILTER_FORMAT:
        if (value < -1 || value > 3) return false;
        q->format = (int)value;
        break;
    case MKT_FILTER_YEAR:
        if (value < 0 || value > 9999) return false;
        q->year = (int)value;
        break;
    case MKT_FILTER_READING_STATUS:
        if (value < MKT_READING_STATUS_ANY || value >= MKT_READING_STATUS_COUNT) return false;
        q->reading_status = (int)value;
        break;
    case MKT_FILTER_PROGRESS:
        if (value < MKT_PROGRESS_ANY || value > MKT_PROGRESS_COMPLETE) return false;
        q->progress = (int)value;
        break;
    default:
        return false;
    }
    return view_query_reload(state);
}

bool mkt_shell_set_country_filter(mkt_shell_state *state, const char *country) {
    if (!state) return false;
    if (!country) country = "";
    if (strlen(country) >= sizeof state->query.country) return false;
    snprintf(state->query.country, sizeof state->query.country, "%s", country);
    return view_query_reload(state);
}

bool mkt_shell_clear_library_query(mkt_shell_state *state) {
    if (!state) return false;
    state->search_text[0] = '\0';
    state->search_cursor = 0;
    state->search_anchor = 0;
    state->search_field_dirty = false;
    state->search_field_submit = false;
    state->search_pending = false;
    mkt_book_query_clear(&state->query);
    if (state->library_sort == MKT_LIBRARY_SORT_RELEVANCE &&
        state->has_sort_before_search) {
        state->library_sort = state->sort_before_search;
        state->library_sort_ascending = state->sort_asc_before_search;
        state->has_sort_before_search = false;
    }
    return view_query_reload(state);
}

static const char *category_error_text(mkt_error err) {
    mkt_string_id id = MKT_S_CATEGORY_ERR_GENERIC;
    switch (err) {
    case MKT_ERR_PATH: id = MKT_S_CATEGORY_ERR_NAME; break;
    case MKT_ERR_DEPTH: id = MKT_S_CATEGORY_ERR_DEPTH; break;
    case MKT_ERR_EXISTS: id = MKT_S_CATEGORY_ERR_EXISTS; break;
    case MKT_ERR_NOT_EMPTY: id = MKT_S_CATEGORY_ERR_NOT_EMPTY; break;
    case MKT_ERR_PERMISSION: id = MKT_S_CATEGORY_ERR_PERMISSION; break;
    default: break;
    }
    return mkt_tr(id);
}

static void scan_card(cui_ctx *ui, mkt_shell_state *state);
static void missing_page_load(mkt_shell_state *state);
static void duplicates_page_load(mkt_shell_state *state);
static void duplicates_page(cui_ctx *ui, mkt_shell_state *state);

static double mkt_now_seconds(void) {
#ifdef _WIN32
    static LARGE_INTEGER freq;
    static int have_freq = 0;
    if (!have_freq) {
        QueryPerformanceFrequency(&freq);
        have_freq = 1;
    }
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart / (double)freq.QuadPart;
#else
    return (double)clock() / (double)CLOCKS_PER_SEC;
#endif
}

/* Lightweight refresh used while a scan runs: reloads books and counts only,
 * without re-reading categories, tags, collections, or reading lists. */
static void mkt_shell_refresh_scan_ui(mkt_shell_state *state) {
    if (!state || !state->db) return;
    mkt_cover_cache_mark_dirty(&state->cover_cache);
    state->book_load_failed = false;
    state->search_failed = false;
    state->built_books = 0;
    mkt_book_list all;
    memset(&all, 0, sizeof all);
    bool all_ok = mkt_repo_books_list_all(state->db, &all) == MKT_OK;
    if (!all_ok) {
        state->book_load_failed = true;
        MKT_LOG_WARN("Book list load failed during scan");
        mkt_book_list_free(&all);
        return;
    }
    state->stats_total_books = 0;
    state->stats_missing_books = 0;
    memset(state->stats_format_counts, 0, sizeof state->stats_format_counts);
    state->stats_root_count = 0;
    for (size_t i = 0; i < all.count; i++) {
        const mkt_book_list_item *book = &all.items[i];
        state->stats_total_books++;
        if (book->missing) state->stats_missing_books++;
        state->stats_format_counts[format_index(book->format)]++;
        if (book->category_id == 0) state->stats_root_count++;
    }
    mkt_book_list_free(&state->duplicate_books_list);
    free(state->duplicate_sizes);
    free(state->duplicate_hashes);
    state->duplicate_sizes = NULL;
    state->duplicate_hashes = NULL;
    state->duplicate_hash_count = 0;
    state->duplicates_dirty = true;
    rebuild_category_counts(state, &all);
    if (mkt_repo_search_options(state->db, &state->search_options) == MKT_OK) {
        state->search_options_loaded = true;
    }
    sanitize_query(state);
    if (mkt_book_query_is_active(&state->query)) {
        mkt_book_list next;
        memset(&next, 0, sizeof next);
        mkt_search_info info;
        memset(&info, 0, sizeof info);
        mkt_error qerr = mkt_repo_search_books(state->db, &state->query, &next, &info);
        if (qerr == MKT_OK) {
            mkt_book_list_free(&state->books);
            state->books = next;
            memset(&next, 0, sizeof next);
            state->search_info = info;
        } else {
            state->search_failed = true;
        }
        mkt_book_list_free(&next);
    } else {
        mkt_book_list_free(&state->books);
        state->books = all;
        memset(&all, 0, sizeof all);
        memset(&state->search_info, 0, sizeof state->search_info);
    }
    mkt_book_list_free(&all);
    rebuild_view_data(state);
    if (state->category_page_open) category_page_load(state);
}

static void start_scan(mkt_shell_state *state) {
    if (!state->db || !state->has_root || !state->root_valid) return;
    stop_scan_job(state);
    if (state->db_path[0] == '\0') {
        set_message(state, true, mkt_tr(MKT_S_SCAN_ERR_START));
        return;
    }
    memset(&state->scan_report, 0, sizeof state->scan_report);
    state->has_scan_report = false;
    state->scan_finished = false;
    state->scan_result = MKT_OK;
    state->scan_start_seconds = mkt_now_seconds();
    state->scan_elapsed_seconds = 0.0;
    state->scan_has_elapsed = false;
    state->scan_last_revision = 0;
    state->last_scan_ui_refresh = mkt_now_seconds();
    state->scan_errors_open = false;
    mkt_scan_error_list_free(&state->scan_errors);
    state->scan_job = mkt_scan_job_start(state->db_path, state->root);
    if (!state->scan_job) {
        set_message(state, true, mkt_tr(MKT_S_SCAN_ERR_START));
    } else if (state->watcher) {
        mkt_fs_watcher_pause(state->watcher, true);
    }
}

/* Read the worker state on the UI thread. Finishes the job when it has ended. */
static bool poll_scan(mkt_shell_state *state) {
    if (!state->scan_job) return false;
    mkt_scan_report report;
    bool finished = false;
    mkt_error result = MKT_OK;
    if (!mkt_scan_job_snapshot(state->scan_job, &report, &finished, &result)) return false;
    state->scan_report = report;
    state->has_scan_report = true;
    if (state->scan_job && report.revision != state->scan_last_revision) {
        state->scan_last_revision = report.revision;
        double now = mkt_now_seconds();
        if (now - state->last_scan_ui_refresh >= 0.5) {
            state->last_scan_ui_refresh = now;
            mkt_shell_refresh_scan_ui(state);
        }
    }
    if (finished) {
        state->scan_result = result;
        state->scan_finished = true;
        state->scan_elapsed_seconds = mkt_now_seconds() - state->scan_start_seconds;
        state->scan_has_elapsed = true;
        mkt_scan_job_free(state->scan_job);
        state->scan_job = NULL;
        if (state->watcher) mkt_fs_watcher_pause(state->watcher, false);
        mkt_shell_refresh_library(state);
        return false;
    }
    return true;
}

static const char *import_error_text(mkt_error err) {
    switch (err) {
    case MKT_ERR_UNSUPPORTED: return mkt_tr(MKT_S_IMPORT_ERR_UNSUPPORTED);
    case MKT_ERR_NOT_FOUND:
    case MKT_ERR_PATH: return mkt_tr(MKT_S_IMPORT_ERR_SOURCE);
    case MKT_ERR_PERMISSION: return mkt_tr(MKT_S_IMPORT_ERR_PERMISSION);
    case MKT_ERR_EXISTS: return mkt_tr(MKT_S_IMPORT_ERR_EXISTS);
    default: return mkt_tr(MKT_S_IMPORT_ERR_IO);
    }
}

static const char *path_basename(const char *path) {
    const char *slash = strrchr(path, '/');
    const char *back = strrchr(path, '\\');
    const char *cut = slash;
    if (back && (!cut || back > cut)) cut = back;
    return cut ? cut + 1 : path;
}

static void import_queue_advance(mkt_shell_state *state);

/* Queue files for import into dest_rel (NULL or "" means the root folder).
 * Name clashes are first confirmed with the user in a dialog. */
static bool start_import_paths_to(mkt_shell_state *state, const char *const *paths,
                                  size_t count, const char *dest_rel) {
    if (!state->db || !state->has_root || !state->root_valid) return false;
    if (state->import_job || state->scan_job || count == 0) return false;
    if (state->dialog == MKT_DIALOG_IMPORT_CONFLICT) return false;
    char dest_copy[1024];
    dest_copy[0] = '\0';
    if (dest_rel && dest_rel[0] != '\0') {
        snprintf(dest_copy, sizeof dest_copy, "%s", dest_rel);
    }
    clear_import_queue(state);
    state->has_import_report = false;
    memset(&state->import_report, 0, sizeof state->import_report);
    snprintf(state->import_dest, sizeof state->import_dest, "%s", dest_copy);
    snprintf(state->import_queue_dest, sizeof state->import_queue_dest, "%s", dest_copy);
    state->import_queue_mode = state->import_mode;
    state->import_queue = calloc(count, sizeof *state->import_queue);
    if (!state->import_queue) {
        set_message(state, true, mkt_tr(MKT_S_IMPORT_ERR_START));
        return false;
    }
    size_t n = 0;
    for (size_t i = 0; i < count; i++) {
        if (!paths[i] || paths[i][0] == '\0') continue;
        snprintf(state->import_queue[n].path, sizeof state->import_queue[n].path,
                 "%s", paths[i]);
        state->import_queue[n].conflict = MKT_IMPORT_KEEP_BOTH;
        n++;
    }
    state->import_queue_count = n;
    state->import_queue_pos = 0;
    if (n == 0) {
        clear_import_queue(state);
        return false;
    }
    import_queue_advance(state);
    return true;
}

static void start_import_job_from_queue(mkt_shell_state *state) {
    size_t remaining = state->import_queue_count;
    const char **paths = calloc(remaining ? remaining : 1, sizeof *paths);
    mkt_import_conflict *conflicts = calloc(remaining ? remaining : 1, sizeof *conflicts);
    if (!paths || !conflicts) {
        free(paths);
        free(conflicts);
        clear_import_queue(state);
        set_message(state, true, mkt_tr(MKT_S_IMPORT_ERR_START));
        return;
    }
    size_t n = 0;
    for (size_t i = 0; i < remaining; i++) {
        if (state->import_queue[i].conflict == MKT_IMPORT_SKIP) continue;
        paths[n] = state->import_queue[i].path;
        conflicts[n] = (mkt_import_conflict)state->import_queue[i].conflict;
        n++;
    }
    if (n == 0) {
        /* The user skipped every file. */
        clear_import_queue(state);
        free(paths);
        free(conflicts);
        state->import_report.total = remaining;
        state->import_report.done = remaining;
        state->import_report.skipped = remaining;
        state->has_import_report = true;
        return;
    }
    state->import_job = mkt_import_job_start(state->root, state->import_queue_dest,
                                             (mkt_import_mode)state->import_queue_mode,
                                             paths, conflicts, n);
    clear_import_queue(state);
    free(paths);
    free(conflicts);
    if (!state->import_job) {
        set_message(state, true, mkt_tr(MKT_S_IMPORT_ERR_START));
    }
}

/* Walk the queue. Open the clash dialog for the next existing file, or start
 * the import job when every file has a decision. */
static void import_queue_advance(mkt_shell_state *state) {
    while (state->import_queue && state->import_queue_pos < state->import_queue_count) {
        mkt_import_item *item = &state->import_queue[state->import_queue_pos];
        if (mkt_import_dest_exists(state->root, state->import_queue_dest, item->path)) {
            snprintf(state->conflict_filename, sizeof state->conflict_filename, "%s",
                     path_basename(item->path));
            snprintf(state->conflict_dest, sizeof state->conflict_dest, "%s",
                     state->import_queue_dest[0] ? state->import_queue_dest
                                                 : mkt_tr(MKT_S_IMPORT_DEST_ROOT));
            state->dialog = MKT_DIALOG_IMPORT_CONFLICT;
            return;
        }
        state->import_queue_pos++;
    }
    start_import_job_from_queue(state);
}

static void finish_import_conflict(mkt_shell_state *state, mkt_import_conflict conflict) {
    if (state->import_queue && state->import_queue_pos < state->import_queue_count) {
        state->import_queue[state->import_queue_pos].conflict = conflict;
        state->import_queue_pos++;
    }
    state->dialog = MKT_DIALOG_NONE;
    import_queue_advance(state);
}

/* Open the file picker and import the chosen file into dest_rel. */
static void pick_and_import(mkt_shell_state *state, const char *dest_rel) {
    char path[1024];
    memset(path, 0, sizeof path);
    if (!cui_app_file_dialog(NULL,
            &(cui_file_dialog_opts){
                .kind = CUI_FILE_OPEN,
                .title = mkt_tr(MKT_S_IMPORT_DIALOG_TITLE),
                .filter_name = mkt_tr(MKT_S_IMPORT_DIALOG_FILTER),
                .filter = "pdf;doc;docx;epub"
            }, path, sizeof path)) {
        return;
    }
    const char *one[1] = { path };
    start_import_paths_to(state, one, 1, dest_rel);
}

/* ------------------------------------------------------------------------ */
/* Book file operations                                                      */
/* ------------------------------------------------------------------------ */

static const mkt_book_list_item *find_book(const mkt_shell_state *state, long long id) {
    if (id == 0) return NULL;
    for (size_t i = 0; i < state->books.count; i++) {
        if (state->books.items[i].id == id) return &state->books.items[i];
    }
    if (state->category_page_open) {
        for (size_t i = 0; i < state->category_books.count; i++) {
            if (state->category_books.items[i].id == id) return &state->category_books.items[i];
        }
    }
    return NULL;
}

static bool book_full_path(const mkt_shell_state *state, const char *rel,
                           char *out, size_t cap) {
    int n = snprintf(out, cap, "%s/%s", state->root, rel);
    return n > 0 && (size_t)n < cap;
}

static long long category_id_for_rel(const mkt_shell_state *state, const char *rel) {
    if (!rel || rel[0] == '\0') return 0;
    for (size_t i = 0; i < state->cats.count; i++) {
        if (strcmp(state->cats.items[i].rel_path, rel) == 0) return state->cats.items[i].id;
    }
    return 0;
}

/* Relative folder path of a category id; the library root for 0. */
static const char *category_rel_for_id(const mkt_shell_state *state, long long category_id) {
    if (category_id == 0) return "";
    for (size_t i = 0; i < state->cats.count; i++) {
        if (state->cats.items[i].id == category_id) return state->cats.items[i].rel_path;
    }
    return "";
}

static void dest_display_text(const mkt_shell_state *state, const char *dest_rel,
                              char *out, size_t cap) {
    (void)state;
    if (dest_rel && dest_rel[0] != '\0') snprintf(out, cap, "%s", dest_rel);
    else snprintf(out, cap, "%s", mkt_tr(MKT_S_IMPORT_DEST_ROOT));
}

static bool shell_busy(const mkt_shell_state *state) {
    return state->scan_job != NULL || state->import_job != NULL;
}

/* One reconciliation scan after our own filesystem change. */
static void schedule_scan_after_fs(mkt_shell_state *state) {
    if (state->watcher) (void)mkt_fs_watcher_take_change(state->watcher);
    if (state->db && state->root_valid && state->db_path[0] != '\0') start_scan(state);
}

/* Run a confirmed move or copy. The filesystem goes first. The database is
 * updated only when the filesystem step succeeds. When the database update
 * fails after a move, the file is moved back. */
static void execute_book_op(mkt_shell_state *state, long long book_id,
                            const char *source_rel, const char *dest_rel,
                            int mode, mkt_import_conflict conflict) {
    if (!state->db || !state->has_root || !state->root_valid) return;
    if (!dest_rel) dest_rel = "";
    char src_copy[1024];
    snprintf(src_copy, sizeof src_copy, "%s", source_rel);
    char dst_copy[1024];
    snprintf(dst_copy, sizeof dst_copy, "%s", dest_rel);

    mkt_import_result res;
    memset(&res, 0, sizeof res);
    mkt_error err = mkt_book_relocate(state->root, src_copy, dst_copy,
                                      (mkt_import_mode)mode, conflict, &res);
    if (err != MKT_OK) {
        char line[900];
        snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_OP_FAILED_FMT), import_error_text(err));
        set_message(state, true, line);
        mkt_shell_refresh_library(state);
        return;
    }

    const char *source_name = path_basename(src_copy);
    char dest_text[1024];
    dest_display_text(state, dst_copy, dest_text, sizeof dest_text);
    long long dest_cat = category_id_for_rel(state, dst_copy);
    char new_key[1024];
    if (!mkt_path_key(res.dest_rel_path, new_key, sizeof new_key)) new_key[0] = '\0';

    if (mode == MKT_IMPORT_MOVE) {
        /* An overwrite replaces the book that had the destination name. */
        (void)mkt_repo_books_delete_other_by_key(state->db, new_key, book_id);
        err = mkt_repo_books_move_path(state->db, book_id, dest_cat,
                                       res.dest_filename, res.dest_rel_path, new_key);
        if (err != MKT_OK) {
            /* Try to move the file back so the library stays consistent. */
            char original_dir[1024];
            original_dir[0] = '\0';
            const char *slash = strrchr(src_copy, '/');
            if (slash) {
                size_t n = (size_t)(slash - src_copy);
                if (n < sizeof original_dir) {
                    memcpy(original_dir, src_copy, n);
                    original_dir[n] = '\0';
                }
            }
            mkt_import_result back;
            mkt_error rollback = mkt_book_relocate(state->root, res.dest_rel_path,
                                                    original_dir, MKT_IMPORT_MOVE,
                                                    MKT_IMPORT_KEEP_BOTH, &back);
            char line[1000];
            if (rollback == MKT_OK) {
                snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_MOVE_FAILED_FMT),
                         mkt_error_name(err));
            } else {
                size_t used = (size_t)snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_MOVE_FAILED_FMT),
                                               mkt_error_name(err));
                if (used < sizeof line) {
                    snprintf(line + used, sizeof line - used, " (%s)", mkt_error_name(rollback));
                }
            }
            set_message(state, true, line);
            mkt_shell_refresh_library(state);
            if (rollback == MKT_OK) schedule_scan_after_fs(state);
            return;
        }
        if (state->clipboard_book_id == book_id && state->clipboard_cut) {
            state->clipboard_book_id = 0;
            state->clipboard_cut = false;
        }
        char line[1200];
        snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_MOVED_FMT), source_name, dest_text);
        set_message(state, false, line);
    } else {
        long long fsize = 0, fmtime = 0;
        (void)mkt_book_file_info(state->root, res.dest_rel_path, &fsize, &fmtime);
        mkt_book_new nb;
        memset(&nb, 0, sizeof nb);
        nb.category_id = dest_cat;
        nb.filename = res.dest_filename;
        nb.rel_path = res.dest_rel_path;
        nb.rel_path_key = new_key;
        nb.format = mkt_book_format_from_name(res.dest_filename);
        nb.file_size = fsize;
        nb.mtime_ns = fmtime;
        long long new_id = 0;
        if (nb.format && new_key[0]) {
            /* An overwrite replaces the record of the file that was replaced. */
            (void)mkt_repo_books_delete_other_by_key(state->db, new_key, 0);
            (void)mkt_repo_books_insert_scan(state->db, &nb, &new_id);
        }
        char line[1200];
        snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_COPIED_FMT), source_name, dest_text);
        set_message(state, false, line);
    }
    mkt_shell_refresh_library(state);
    schedule_scan_after_fs(state);
}

static void finish_book_conflict(mkt_shell_state *state, mkt_import_conflict conflict) {
    state->dialog = MKT_DIALOG_NONE;
    if (!state->book_op_active) return;
    state->book_op_active = false;
    if (conflict == MKT_IMPORT_SKIP) return;
    long long id = state->book_op_id;
    int mode = state->book_op_mode;
    char src[1024], dst[1024];
    snprintf(src, sizeof src, "%s", state->book_op_source_rel);
    snprintf(dst, sizeof dst, "%s", state->book_op_dest_rel);
    execute_book_op(state, id, src, dst, mode, conflict);
}

/* Start a move or copy of one book. A name clash opens the clash dialog. */
static void begin_book_op(mkt_shell_state *state, long long book_id,
                          const char *source_rel, const char *dest_rel, int mode) {
    if (!state->db || !state->has_root || !state->root_valid) return;
    if (shell_busy(state)) {
        set_message(state, true, mkt_tr(MKT_S_BOOK_BUSY));
        return;
    }
    if (state->dialog != MKT_DIALOG_NONE) return;
    if (!dest_rel) dest_rel = "";
    char src[1024], dst[1024];
    snprintf(src, sizeof src, "%s", source_rel);
    snprintf(dst, sizeof dst, "%s", dest_rel);
    char full[2200];
    if (book_full_path(state, src, full, sizeof full) &&
        mkt_import_dest_exists(state->root, dst, full)) {
        snprintf(state->conflict_filename, sizeof state->conflict_filename, "%s",
                 path_basename(src));
        snprintf(state->conflict_dest, sizeof state->conflict_dest, "%s",
                 dst[0] ? dst : mkt_tr(MKT_S_IMPORT_DEST_ROOT));
        snprintf(state->book_op_source_rel, sizeof state->book_op_source_rel, "%s", src);
        snprintf(state->book_op_dest_rel, sizeof state->book_op_dest_rel, "%s", dst);
        state->book_op_id = book_id;
        state->book_op_mode = mode;
        state->book_op_active = true;
        state->dialog = MKT_DIALOG_BOOK_CONFLICT;
        return;
    }
    execute_book_op(state, book_id, src, dst, mode, MKT_IMPORT_KEEP_BOTH);
}

static void do_remove_book(mkt_shell_state *state, long long book_id) {
    state->dialog = MKT_DIALOG_NONE;
    state->action_book_id = 0;
    state->action_from_details = false;
    const mkt_book_list_item *book = find_book(state, book_id);
    if (!book || !state->db) return;
    char name[256];
    snprintf(name, sizeof name, "%s", book->filename);
    if (mkt_repo_books_hide(state->db, book_id) != MKT_OK) {
        set_message(state, true, mkt_tr(MKT_S_CATEGORY_ERR_GENERIC));
        return;
    }
    if (state->clipboard_book_id == book_id) {
        state->clipboard_book_id = 0;
        state->clipboard_cut = false;
    }
    mkt_shell_refresh_library(state);
    char line[900];
    snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_REMOVED_FMT), name);
    set_message(state, false, line);
}

static void do_delete_book_file(mkt_shell_state *state, long long book_id) {
    state->dialog = MKT_DIALOG_NONE;
    bool back_to_details =
        (state->action_from_details || state->action_book_id <= 0) &&
        state->details_loaded;
    state->action_book_id = 0;
    state->action_from_details = false;
    const mkt_book_list_item *book = find_book(state, book_id);
    if (!book || !state->db || !state->root_valid) return;
    char name[256];
    snprintf(name, sizeof name, "%s", book->filename);
    char rel[1024];
    snprintf(rel, sizeof rel, "%s", book->rel_path);
    mkt_error err = mkt_book_delete_file(state->root, rel);
    if (err != MKT_OK) {
        char line[900];
        snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_DELETE_FAILED_FMT),
                 import_error_text(err));
        set_message(state, true, line);
        if (back_to_details) state->page = MKT_PAGE_BOOK;
        return;
    }
    if (mkt_repo_books_delete(state->db, book_id) != MKT_OK) {
        set_message(state, true, mkt_tr(MKT_S_CATEGORY_ERR_GENERIC));
    } else {
        char line[900];
        snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_DELETED_FMT), name);
        set_message(state, false, line);
    }
    if (state->clipboard_book_id == book_id) {
        state->clipboard_book_id = 0;
        state->clipboard_cut = false;
    }
    mkt_shell_refresh_library(state);
    schedule_scan_after_fs(state);
}

/* Read the import worker state. When it ends, index the new files with a scan. */
static void poll_import(mkt_shell_state *state) {
    if (!state->import_job) return;
    mkt_import_report report;
    bool finished = false;
    if (!mkt_import_job_snapshot(state->import_job, &report, &finished)) return;
    state->import_report = report;
    state->has_import_report = true;
    if (finished) {
        mkt_import_job_free(state->import_job);
        state->import_job = NULL;
        /* The files just written should not start a second watcher scan. */
        if (state->watcher) (void)mkt_fs_watcher_take_change(state->watcher);
        start_scan(state);
    }
}

static void choose_library_folder(mkt_shell_state *state) {
    char path[1024];
    memset(path, 0, sizeof path);
    if (!cui_app_file_dialog(NULL,
            &(cui_file_dialog_opts){
                .kind = CUI_FILE_FOLDER,
                .title = mkt_tr(MKT_S_LIBRARY_PICKER_TITLE)
            }, path, sizeof path)) {
        return;
    }
    if (path[0] == '\0') {
        set_message(state, true, mkt_tr(MKT_S_LIBRARY_PICKER_FAILED));
        return;
    }
    stop_import_job(state);
    stop_scan_job(state);
    clear_import_queue(state);
    if (state->dialog == MKT_DIALOG_IMPORT_CONFLICT) state->dialog = MKT_DIALOG_NONE;
    state->has_scan_report = false;
    state->has_import_report = false;
    state->scan_finished = false;
    state->import_dest[0] = '\0';
    state->clipboard_book_id = 0;
    state->clipboard_cut = false;
    state->book_op_active = false;
    if (state->dialog == MKT_DIALOG_BOOK_CONFLICT ||
        state->dialog == MKT_DIALOG_REMOVE_BOOK ||
        state->dialog == MKT_DIALOG_DELETE_BOOK_FILE ||
        state->page == MKT_PAGE_BOOK) {
        state->dialog = MKT_DIALOG_NONE;
    }
    mkt_error err = mkt_library_set_root(state->db, path);
    if (err != MKT_OK) {
        set_message(state, true, mkt_tr(MKT_S_LIBRARY_INVALID_ROOT));
        MKT_LOG_WARN("Cannot set library root %s: %s", path, mkt_error_name(err));
        return;
    }
    state->selected_id = 0;
    mkt_shell_close_category_page(state);
    mkt_shell_refresh_library(state);
    set_message(state, false, mkt_tr(MKT_S_LIBRARY_ROOT_SET));
    if (state->db && state->root_valid && state->db_path[0] != '\0') start_scan(state);
}

static const char *format_label(int index) {
    switch (index) {
    case 0: return "PDF";
    case 1: return "DOC";
    case 2: return "DOCX";
    default: return "EPUB";
    }
}

static void metric_card(cui_ctx *ui, const char *label, size_t value) {
    char text[32];
    snprintf(text, sizeof text, "%d", (int)value);
    cui_card(ui, .gap = 4, .pad = 16, .min_width = 140) {
        cui_secondary(ui, label);
        cui_text(ui, text, .font = CUI_FONT_DISPLAY, .size = 22);
    }
}

/* Dashboard: one summary card per number that matters at a glance. */
static void dashboard_cards(cui_ctx *ui, mkt_shell_state *state) {
    cui_box(ui, .dir = CUI_GRID, .columns = 4, .min_column_width = 150, .gap = 12,
            .width = CUI_FILL) {
        metric_card(ui, mkt_tr(MKT_S_DASHBOARD_TOTAL), state->stats_total_books);
        metric_card(ui, mkt_tr(MKT_S_DASHBOARD_CATEGORIES), state->cats.count);
        metric_card(ui, mkt_tr(MKT_S_DASHBOARD_UNCATEGORIZED), state->stats_root_count);
        {
            bool clicked = false;
            cui_card_opts co = { .gap = 4, .pad = 16, .min_width = 140, .hoverable = true };
            if (cui_card_begin(ui, &co)) clicked = true;
            cui_secondary(ui, mkt_tr(MKT_S_DASHBOARD_MISSING));
            char text[32];
            snprintf(text, sizeof text, "%d", (int)state->stats_missing_books);
            cui_text(ui, text, .font = CUI_FONT_DISPLAY, .size = 22);
            cui_card_end(ui);
            if (clicked) {
                state->page = MKT_PAGE_MISSING;
                missing_page_load(state);
            }
        }
    }
}

/* The browser area of the library page is a fixed-height viewport inside the
 * page scroll. Virtual lists scroll inside it, so only visible rows are built. */
static float browser_height(cui_ctx *ui) {
    float h = cui_viewport_size(ui).y - 140.0f;
    if (h < 360.0f) h = 360.0f;
    if (h > 900.0f) h = 900.0f;
    return h;
}

static const char *category_label_for(const mkt_shell_state *state, long long category_id) {
    if (category_id != 0) {
        for (size_t i = 0; i < state->cats.count; i++) {
            if (state->cats.items[i].id == category_id) return state->cats.items[i].rel_path;
        }
    }
    return mkt_tr(MKT_S_CATEGORIES_UNCATEGORIZED);
}

/* Append a metadata part after a middle-dot separator, cutting at a UTF-8
 * boundary when the buffer is full. */
static void meta_append(char *buf, size_t cap, const char *part) {
    if (!buf || cap == 0 || !part || !part[0]) return;
    size_t len = strlen(buf);
    const char *sep = len > 0 ? " \xC2\xB7 " : "";
    size_t sep_len = strlen(sep);
    if (len + sep_len + 1 >= cap) return;
    memcpy(buf + len, sep, sep_len);
    len += sep_len;
    size_t room = cap - len - 1;
    size_t plen = strlen(part);
    if (plen > room) {
        plen = room;
        while (plen > 0 && ((unsigned char)part[plen] & 0xC0u) == 0x80u) plen--;
    }
    memcpy(buf + len, part, plen);
    buf[len + plen] = '\0';
}

static const char *reading_status_filter_label(int status);

static void book_row_data(cui_ctx *ui, mkt_shell_state *state,
                          const mkt_book_list_item *book, bool detailed,
                          mkt_book_row_data *data, char *meta, size_t meta_cap) {
    memset(data, 0, sizeof *data);
    data->title = book_title_text(book);
    data->author = book->author;
    data->format = format_label(format_index(book->format));
    data->missing = book->missing;
    data->selected = book->id == state->focused_book_id;
    data->cover = mkt_cover_cache_get(ui, &state->cover_cache, book->id, book->cover_path);
    if (state->db) {
        int reading_status = MKT_READING_STATUS_UNSET;
        if (mkt_repo_reading_status_get(state->db, book->id, &reading_status) == MKT_OK &&
            reading_status != MKT_READING_STATUS_UNSET &&
            reading_status != MKT_READING_STATUS_ANY) {
            data->status = reading_status_filter_label(reading_status);
        } else {
            data->status = NULL;
        }
    } else {
        data->status = NULL;
    }
    if (!detailed) return;
    meta[0] = '\0';
    meta_append(meta, meta_cap, book->publisher);
    if (book->pub_year > 0) {
        char year[16];
        snprintf(year, sizeof year, "%d", book->pub_year);
        meta_append(meta, meta_cap, year);
    }
    meta_append(meta, meta_cap, category_label_for(state, book->category_id));
    if (book->added_at[0] != '\0') {
        char date[24], label[80];
        size_t n = 0;
        while (n < 10 && n + 1 < sizeof date && book->added_at[n] != '\0') {
            date[n] = book->added_at[n];
            n++;
        }
        date[n] = '\0';
        if (n > 0) {
            snprintf(label, sizeof label, mkt_tr(MKT_S_LIBRARY_ROW_ADDED_FMT), date);
            meta_append(meta, meta_cap, label);
        }
    }
    if (state->db) {
        mkt_reading_progress progress;
        memset(&progress, 0, sizeof progress);
        if (mkt_repo_reading_progress_get(state->db, book->id, &progress) == MKT_OK && progress.has_row) {
            char label[80];
            label[0] = '\0';
            if (strcmp(progress.position_kind, "page") == 0 && progress.page > 0) {
                if (progress.total_pages > 0)
                    snprintf(label, sizeof label, "p.%d/%d", progress.page, progress.total_pages);
                else
                    snprintf(label, sizeof label, "p.%d", progress.page);
            } else if (strcmp(progress.position_kind, "chapter") == 0 && progress.chapter[0]) {
                snprintf(label, sizeof label, "ch.%s", progress.chapter);
            } else if (progress.percent > 0) {
                snprintf(label, sizeof label, "%.0f%%", progress.percent);
            }
            if (label[0]) meta_append(meta, meta_cap, label);
        }
    }
    data->meta = meta;
}

static void book_context_menu(cui_ctx *ui, mkt_shell_state *state, long long book_id);

static void open_book_from_view(mkt_shell_state *state, long long book_id) {
    state->focused_book_id = book_id;
    state->message[0] = '\0';
    state->message_error = false;
    (void)mkt_shell_open_book_details(state, book_id);
}

/* Compact list: virtualized rows of fixed height. The Library always uses
 * this fixed simple list for its results. */
static void library_book_list(cui_ctx *ui, mkt_shell_state *state, const mkt_book_list *books,
                              const size_t *order, bool detailed, int height_px) {
    if (!state->has_root || !state->root_valid || !state->db) return;
    size_t n = books->count;
    if (n == 0) return;
    float row_h = detailed ? MKT_BOOK_ROW_DETAILED_HEIGHT : MKT_BOOK_ROW_COMPACT_HEIGHT;
    int count = n > (size_t)0x7fffffff ? 0x7fffffff : (int)n;
    int first = 0, last = 0;
    int list_h = (height_px > 0) ? height_px : browser_height(ui);
    cui_virtual_list(ui, detailed ? "library-detailed-rows" : "library-compact-rows",
                     count, row_h, CUI_PX(list_h), &first, &last) {
        for (int i = first; i < last; i++) {
            const mkt_book_list_item *book = ordered_book_in(books, order, (size_t)i, NULL);
            if (!book) continue;
            char meta[768];
            mkt_book_row_data data;
            book_row_data(ui, state, book, detailed, &data, meta, sizeof meta);
            cui_push_id_int(ui, (int)book->id);
            bool clicked = mkt_book_row(ui, &data, detailed);
            if (cui_focus_visible(ui, cui_last_id(ui))) {
                state->focused_book_id = book->id;
            }
            state->built_books++;
            if (clicked) {
                double now = cui_time(ui);
                if (state->last_clicked_book_id == book->id &&
                    (now - state->last_click_time) <= 0.4) {
                    open_book_from_view(state, book->id);
                    state->last_clicked_book_id = 0;
                } else {
                    state->focused_book_id = book->id;
                    state->last_clicked_book_id = book->id;
                    state->last_click_time = now;
                }
            }
            book_context_menu(ui, state, book->id);
            cui_pop_id(ui);
        }
    }
}

static const char *cover_kind_label(const char *kind) {
    if (!kind || !kind[0]) return mkt_tr(MKT_S_COVER_NONE);
    if (strcmp(kind, "custom") == 0) return mkt_tr(MKT_S_COVER_KIND_CUSTOM);
    if (strcmp(kind, "generated") == 0) return mkt_tr(MKT_S_COVER_KIND_GENERATED);
    if (strcmp(kind, "extracted") == 0) return mkt_tr(MKT_S_COVER_KIND_EXTRACTED);
    return mkt_tr(MKT_S_COVER_NONE);
}

static void choose_book_cover(mkt_shell_state *state, long long book_id) {
    const mkt_book_list_item *book = find_book(state, book_id);
    if (!book || !state->db) return;
    char book_name[256];
    snprintf(book_name, sizeof book_name, "%s", book->filename);
    char path[1024];
    memset(path, 0, sizeof path);
    if (!cui_app_file_dialog(NULL,
            &(cui_file_dialog_opts){
                .kind = CUI_FILE_OPEN,
                .title = mkt_tr(MKT_S_COVER_DIALOG_TITLE),
                .filter_name = mkt_tr(MKT_S_COVER_DIALOG_FILTER),
                .filter = "png;jpg;jpeg"
            }, path, sizeof path)) {
        return;
    }
    mkt_error err = mkt_book_set_custom_cover(state->db, book_id, path);
    if (err != MKT_OK) {
        set_message(state, true, mkt_tr(MKT_S_COVER_FAILED));
        return;
    }
    mkt_shell_refresh_library(state);
    char line[400];
    snprintf(line, sizeof line, mkt_tr(MKT_S_COVER_CHANGED_FMT), book_name);
    set_message(state, false, line);
}

/* ------------------------------------------------------------------------ */
/* Book actions: context menu, active-book menu, and shortcuts (T14)        */
/* ------------------------------------------------------------------------ */

static long long active_library_book(const mkt_shell_state *state) {
    return find_book(state, state->focused_book_id) ? state->focused_book_id : 0;
}

static void book_open_action(mkt_shell_state *state, long long book_id) {
    const mkt_book_list_item *book = find_book(state, book_id);
    if (!book) return;
    char full[2200];
    if (!book_full_path(state, book->rel_path, full, sizeof full) ||
        !mkt_platform_open_path(full)) {
        char line[400];
        snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_OPEN_FAILED_FMT), book->filename);
        set_message(state, true, line);
    }
}

static void book_reveal_action(mkt_shell_state *state, long long book_id) {
    const mkt_book_list_item *book = find_book(state, book_id);
    if (!book) return;
    char full[2200];
    if (!book_full_path(state, book->rel_path, full, sizeof full) ||
        !mkt_platform_reveal_path(full)) {
        char line[400];
        snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_OPEN_FAILED_FMT), book->filename);
        set_message(state, true, line);
    }
}

static void book_clipboard_action(mkt_shell_state *state, long long book_id, bool cut) {
    if (!find_book(state, book_id)) return;
    state->clipboard_book_id = book_id;
    state->clipboard_cut = cut;
    set_message(state, false,
                mkt_tr(cut ? MKT_S_BOOK_CUT_MSG : MKT_S_BOOK_COPIED_MSG));
}

/* Paste the app clipboard into the folder of the book used as the target. */
static void book_paste_here(mkt_shell_state *state, long long target_book_id) {
    const mkt_book_list_item *target = find_book(state, target_book_id);
    const mkt_book_list_item *clip = find_book(state, state->clipboard_book_id);
    if (!target || !clip) return;
    char src[1024], dst[1024];
    snprintf(src, sizeof src, "%s", clip->rel_path);
    snprintf(dst, sizeof dst, "%s", category_rel_for_id(state, target->category_id));
    long long clip_id = clip->id;
    int mode = state->clipboard_cut ? MKT_IMPORT_MOVE : MKT_IMPORT_COPY;
    begin_book_op(state, clip_id, src, dst, mode);
}

static void book_edit_action(mkt_shell_state *state, long long book_id) {
    if (mkt_shell_open_book_details(state, book_id)) {
        (void)mkt_shell_open_metadata_edit(state);
    }
}

static void book_open_move_dialog(mkt_shell_state *state, long long book_id) {
    if (shell_busy(state)) {
        set_message(state, true, mkt_tr(MKT_S_BOOK_BUSY));
        return;
    }
    if (state->dialog != MKT_DIALOG_NONE) return;
    const mkt_book_list_item *book = find_book(state, book_id);
    if (!book) return;
    int sel = 0;
    for (size_t i = 0; i < state->cats.count; i++) {
        if (state->cats.items[i].id == book->category_id) {
            sel = (int)i + 1;
            break;
        }
    }
    state->move_book_id = book_id;
    state->move_dest_index = sel;
    state->dialog = MKT_DIALOG_MOVE_BOOK;
}

static void book_open_remove_dialog(mkt_shell_state *state, long long book_id) {
    if (!find_book(state, book_id)) return;
    state->action_book_id = book_id;
    state->action_from_details = false;
    state->dialog = MKT_DIALOG_REMOVE_BOOK;
}

static void book_open_delete_dialog(mkt_shell_state *state, long long book_id) {
    if (!find_book(state, book_id)) return;
    state->action_book_id = book_id;
    state->action_from_details = false;
    state->dialog = MKT_DIALOG_DELETE_BOOK_FILE;
}

/* Shared menu items for a book context menu and the toolbar actions menu. */
static void book_action_items(cui_ctx *ui, mkt_shell_state *state, long long book_id) {
    bool busy = shell_busy(state);
    bool can_paste = find_book(state, state->clipboard_book_id) != NULL;
    if (cui_menu_item(ui, mkt_tr(MKT_S_BOOK_OPEN), .icon = CUI_ICON_FILE,
                      .shortcut = mkt_tr(MKT_S_SHORTCUT_OPEN), .disabled = busy)) {
        book_open_action(state, book_id);
    }
    if (cui_menu_item(ui, mkt_tr(MKT_S_BOOK_REVEAL), .icon = CUI_ICON_FOLDER_OPEN,
                      .disabled = busy)) {
        book_reveal_action(state, book_id);
    }
    if (cui_menu_item(ui, mkt_tr(MKT_S_BOOK_DETAILS_EDIT), .icon = CUI_ICON_PENCIL,
                      .shortcut = mkt_tr(MKT_S_SHORTCUT_EDIT), .disabled = busy)) {
        book_edit_action(state, book_id);
    }
    if (cui_menu_item(ui, mkt_tr(MKT_S_COVER_CHANGE), .icon = CUI_ICON_IMAGE,
                      .disabled = busy)) {
        choose_book_cover(state, book_id);
    }
    cui_menu_separator(ui);
    if (cui_menu_item(ui, mkt_tr(MKT_S_BOOK_COPY), .icon = CUI_ICON_COPY,
                      .shortcut = mkt_tr(MKT_S_SHORTCUT_COPY), .disabled = busy)) {
        book_clipboard_action(state, book_id, false);
    }
    if (cui_menu_item(ui, mkt_tr(MKT_S_BOOK_CUT), .icon = CUI_ICON_SCISSORS,
                      .shortcut = mkt_tr(MKT_S_SHORTCUT_CUT), .disabled = busy)) {
        book_clipboard_action(state, book_id, true);
    }
    if (cui_menu_item(ui, mkt_tr(MKT_S_BOOK_PASTE), .icon = CUI_ICON_CLIPBOARD,
                      .shortcut = mkt_tr(MKT_S_SHORTCUT_PASTE),
                      .disabled = busy || !can_paste)) {
        book_paste_here(state, book_id);
    }
    if (cui_menu_item(ui, mkt_tr(MKT_S_BOOK_MOVE_TO), .icon = CUI_ICON_FOLDER_OPEN,
                      .shortcut = mkt_tr(MKT_S_SHORTCUT_MOVE), .disabled = busy)) {
        book_open_move_dialog(state, book_id);
    }
    cui_menu_separator(ui);
    if (cui_menu_item(ui, mkt_tr(MKT_S_BOOK_REMOVE), .icon = CUI_ICON_INBOX,
                      .shortcut = mkt_tr(MKT_S_SHORTCUT_REMOVE), .disabled = busy)) {
        book_open_remove_dialog(state, book_id);
    }
    if (cui_menu_item(ui, mkt_tr(MKT_S_BOOK_DELETE_FILE), .icon = CUI_ICON_TRASH_2,
                      .shortcut = mkt_tr(MKT_S_SHORTCUT_DELETE_FILE),
                      .danger = true, .disabled = busy)) {
        book_open_delete_dialog(state, book_id);
    }
}

static void book_context_menu(cui_ctx *ui, mkt_shell_state *state, long long book_id) {
    if (!find_book(state, book_id)) return;
    char id[64];
    snprintf(id, sizeof id, "book-context-%lld", book_id);
    cui_context_menu(ui, id) {
        book_action_items(ui, state, book_id);
    }
}

/* Keyboard shortcuts act on the focused library book. */
static void handle_library_shortcuts(cui_ctx *ui, mkt_shell_state *state) {
    if (state->page != MKT_PAGE_LIBRARY || state->dialog != MKT_DIALOG_NONE) return;
    if (cui_wants_keyboard(ui)) return;
    if ((state->search_field_active && state->search_field_id &&
         cui_focused_id(ui) == state->search_field_id) ||
        (state->category_search_field_active && state->category_search_field_id &&
         cui_focused_id(ui) == state->category_search_field_id)) {
        return;
    }
    long long book_id = active_library_book(state);
    if (book_id == 0) return;
    if (cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_E) ||
        cui_shortcut(ui, 0, CUI_KEY_F2)) {
        book_edit_action(state, book_id);
    } else if (cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_M)) {
        book_open_move_dialog(state, book_id);
    } else if (cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_C)) {
        book_clipboard_action(state, book_id, false);
    } else if (cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_X)) {
        book_clipboard_action(state, book_id, true);
    } else if (cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_V)) {
        book_paste_here(state, book_id);
    } else if (cui_shortcut(ui, CUI_MOD_PRIMARY | CUI_MOD_SHIFT, CUI_KEY_DELETE) ||
               cui_shortcut(ui, CUI_MOD_SHIFT, CUI_KEY_DELETE)) {
        book_open_delete_dialog(state, book_id);
    } else if (cui_shortcut(ui, 0, CUI_KEY_DELETE)) {
        book_open_remove_dialog(state, book_id);
    }
}

/* Requested file operation from the details dialog, run after the dialog
 * block so it never mutates state while the dialog is being drawn. */
enum { MKT_BOOK_ACTION_NONE = 0, MKT_BOOK_ACTION_MOVE, MKT_BOOK_ACTION_PASTE };

typedef struct mkt_book_action_request {
    int action;
    long long book_id;
    int mode;
    bool cover;
    char source_rel[1024];
    char dest_rel[1024];
} mkt_book_action_request;

/* Actions for the book shown in the details dialog: open, reveal, copy, cut,
 * move, paste, change cover, remove from the library, or delete the file.
 * They live in the dialog so the library page has no separate selected-book
 * card. File operations are requested and run after the dialog frame. */
static void book_actions_section(cui_ctx *ui, mkt_shell_state *state,
                                 const mkt_book_details *d,
                                 mkt_book_action_request *req) {
    bool busy = shell_busy(state);
    const mkt_book_list_item *clip = find_book(state, state->clipboard_book_id);
    long long clip_id = clip ? clip->id : 0;
    char clip_rel[1024];
    clip_rel[0] = '\0';
    if (clip) snprintf(clip_rel, sizeof clip_rel, "%s", clip->rel_path);
    bool clip_cut = state->clipboard_cut;

    cui_column(ui, .gap = 8, .width = CUI_FILL) {
        cui_label(ui, mkt_tr(MKT_S_BOOK_ACTIONS_TITLE));
        cui_disabled_scope(ui, busy) {
            cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER, .wrap = true) {
                if (cui_button(ui, mkt_tr(MKT_S_BOOK_OPEN), .icon = CUI_ICON_FILE,
                               .size = CUI_SIZE_SM)) {
                    char full[2200];
                    if (book_full_path(state, d->rel_path, full, sizeof full) &&
                        mkt_platform_open_path(full)) {
                        /* The system opened the file. */
                    } else {
                        char line[400];
                        snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_OPEN_FAILED_FMT),
                                 d->filename);
                        set_message(state, true, line);
                    }
                }
                if (cui_button(ui, mkt_tr(MKT_S_BOOK_REVEAL), .icon = CUI_ICON_FOLDER_OPEN,
                               .size = CUI_SIZE_SM)) {
                    char full[2200];
                    if (!book_full_path(state, d->rel_path, full, sizeof full) ||
                        !mkt_platform_reveal_path(full)) {
                        char line[400];
                        snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_OPEN_FAILED_FMT),
                                 d->filename);
                        set_message(state, true, line);
                    }
                }
                if (cui_button(ui, mkt_tr(MKT_S_BOOK_COPY), .icon = CUI_ICON_COPY,
                               .size = CUI_SIZE_SM)) {
                    state->clipboard_book_id = d->id;
                    state->clipboard_cut = false;
                    set_message(state, false, mkt_tr(MKT_S_BOOK_COPIED_MSG));
                }
                if (cui_button(ui, mkt_tr(MKT_S_BOOK_CUT), .icon = CUI_ICON_SCISSORS,
                               .size = CUI_SIZE_SM)) {
                    state->clipboard_book_id = d->id;
                    state->clipboard_cut = true;
                    set_message(state, false, mkt_tr(MKT_S_BOOK_CUT_MSG));
                }
                if (cui_button(ui, mkt_tr(MKT_S_COVER_CHANGE), .icon = CUI_ICON_IMAGE,
                               .size = CUI_SIZE_SM)) {
                    req->cover = true;
                }
            }

            size_t cat_count = state->cats.count;
            const char **items = malloc((cat_count + 1) * sizeof *items);
            if (items) {
                items[0] = mkt_tr(MKT_S_IMPORT_DEST_ROOT);
                for (size_t i = 0; i < cat_count; i++) {
                    items[i + 1] = state->cats.items[i].rel_path;
                }
                int sel = state->move_dest_index;
                if (sel < 0 || (size_t)sel > cat_count) sel = 0;
                state->move_dest_index = sel;
                cui_row(ui, .gap = 8, .align = CUI_ALIGN_END, .wrap = true) {
                    if (cui_select(ui, "book-move-dest", items, (int)(cat_count + 1), &sel,
                                   .label = mkt_tr(MKT_S_BOOK_DEST_LABEL),
                                   .width = CUI_PX(230))) {
                        state->move_dest_index = sel;
                    }
                    char dest_rel[1024];
                    dest_rel[0] = '\0';
                    if (state->move_dest_index > 0 &&
                        (size_t)state->move_dest_index <= cat_count) {
                        snprintf(dest_rel, sizeof dest_rel, "%s", items[state->move_dest_index]);
                    }
                    if (cui_button(ui, mkt_tr(MKT_S_BOOK_MOVE), .icon = CUI_ICON_FOLDER_OPEN,
                                   .size = CUI_SIZE_SM)) {
                        req->action = MKT_BOOK_ACTION_MOVE;
                        req->book_id = d->id;
                        req->mode = MKT_IMPORT_MOVE;
                        snprintf(req->source_rel, sizeof req->source_rel, "%s", d->rel_path);
                        snprintf(req->dest_rel, sizeof req->dest_rel, "%s", dest_rel);
                    }
                    if (cui_button(ui, mkt_tr(MKT_S_BOOK_PASTE), .icon = CUI_ICON_CLIPBOARD,
                                   .size = CUI_SIZE_SM, .disabled = clip_id == 0)) {
                        if (clip_id != 0) {
                            req->action = MKT_BOOK_ACTION_PASTE;
                            req->book_id = clip_id;
                            req->mode = clip_cut ? MKT_IMPORT_MOVE : MKT_IMPORT_COPY;
                            snprintf(req->source_rel, sizeof req->source_rel, "%s", clip_rel);
                            snprintf(req->dest_rel, sizeof req->dest_rel, "%s", dest_rel);
                        }
                    }
                }
                free(items);
            }

            cui_row(ui, .gap = 8, .wrap = true) {
                if (cui_button(ui, mkt_tr(MKT_S_BOOK_REMOVE), .icon = CUI_ICON_INBOX,
                               .variant = CUI_BUTTON_OUTLINE, .size = CUI_SIZE_SM)) {
                    state->action_book_id = d->id;
                    state->action_from_details = true;
                    state->dialog = MKT_DIALOG_REMOVE_BOOK;
                }
                if (cui_button(ui, mkt_tr(MKT_S_BOOK_DELETE_FILE), .icon = CUI_ICON_TRASH_2,
                               .variant = CUI_BUTTON_DANGER, .size = CUI_SIZE_SM)) {
                    state->action_book_id = d->id;
                    state->action_from_details = true;
                    state->dialog = MKT_DIALOG_DELETE_BOOK_FILE;
                }
            }
        }
    }
}

static const mkt_string_id g_categories_view_label_ids[MKT_CATEGORIES_VIEW_COUNT] = {
    [MKT_CATEGORIES_VIEW_GRID] = MKT_S_CATEGORIES_VIEW_GRID,
    [MKT_CATEGORIES_VIEW_LIST] = MKT_S_CATEGORIES_VIEW_LIST
};

static const char *const g_categories_view_icons[MKT_CATEGORIES_VIEW_COUNT] = {
    [MKT_CATEGORIES_VIEW_GRID] = CUI_ICON_GRID_3X3,
    [MKT_CATEGORIES_VIEW_LIST] = CUI_ICON_LIST
};

static const mkt_string_id g_sort_label_ids[MKT_LIBRARY_SORT_COUNT] = {
    [MKT_LIBRARY_SORT_TITLE] = MKT_S_LIBRARY_SORT_TITLE,
    [MKT_LIBRARY_SORT_AUTHOR] = MKT_S_LIBRARY_SORT_AUTHOR,
    [MKT_LIBRARY_SORT_YEAR] = MKT_S_LIBRARY_SORT_YEAR,
    [MKT_LIBRARY_SORT_ADDED] = MKT_S_LIBRARY_SORT_ADDED,
    [MKT_LIBRARY_SORT_FILENAME] = MKT_S_LIBRARY_SORT_FILENAME,
    [MKT_LIBRARY_SORT_RELEVANCE] = MKT_S_SEARCH_SORT_RELEVANCE
};

/* Scroll the Library result list back to the top after changing the query or sort. */
static void library_reset_scrolls(cui_ctx *ui) {
    cui_scroll_to(ui, "library-compact-rows", 0.0f);
}

/* ------------------------------------------------------------------------ */
/* Search, combined filters, and active chips (T13)                         */
/* ------------------------------------------------------------------------ */

#define MKT_SEARCH_DEBOUNCE 0.12 /* seconds to wait after typing before querying */

static const char *reading_status_filter_label(int status) {
    switch (status) {
    case MKT_READING_STATUS_UNSET: return mkt_tr(MKT_S_STATUS_UNSET);
    case MKT_READING_STATUS_MUST_READ: return mkt_tr(MKT_S_STATUS_MUST_READ);
    case MKT_READING_STATUS_WANT_TO_READ: return mkt_tr(MKT_S_STATUS_WANT_TO_READ);
    case MKT_READING_STATUS_CURRENTLY_READING: return mkt_tr(MKT_S_STATUS_CURRENTLY_READING);
    case MKT_READING_STATUS_PAUSED: return mkt_tr(MKT_S_STATUS_PAUSED);
    case MKT_READING_STATUS_COMPLETED: return mkt_tr(MKT_S_STATUS_COMPLETED);
    case MKT_READING_STATUS_DROPPED: return mkt_tr(MKT_S_STATUS_DROPPED);
    default: return "";
    }
}

static const char *progress_filter_label(int progress) {
    switch (progress) {
    case MKT_PROGRESS_NOT_STARTED: return mkt_tr(MKT_S_PROGRESS_NOT_STARTED);
    case MKT_PROGRESS_IN_PROGRESS: return mkt_tr(MKT_S_PROGRESS_IN_PROGRESS);
    case MKT_PROGRESS_COMPLETE: return mkt_tr(MKT_S_PROGRESS_COMPLETE);
    default: return "";
    }
}

/* Cut at a UTF-8 boundary so a chip never shows a broken code point. */
static void truncate_utf8(char *text, size_t max_bytes) {
    size_t len = strlen(text);
    if (len <= max_bytes) return;
    len = max_bytes;
    while (len > 0 && ((unsigned char)text[len] & 0xC0u) == 0x80u) len--;
    text[len] = '\0';
}

/* One selected filter chip. Clicking it returns true so the caller can clear
 * that filter; a tooltip names the removal action. */
static bool filter_chip(cui_ctx *ui, const char *display, const char *key) {
    char label[420];
    char tip[400];
    snprintf(label, sizeof label, "%s##%s", display, key);
    snprintf(tip, sizeof tip, mkt_tr(MKT_S_FILTER_REMOVE_FMT), display);
    bool selected = true;
    bool clicked = cui_chip(ui, label, &selected);
    cui_tooltip(ui, tip);
    return clicked;
}

static void filter_chip_display(char *out, size_t cap, mkt_string_id field_label,
                                const char *value) {
    char clipped[80];
    snprintf(clipped, sizeof clipped, "%s", value ? value : "");
    truncate_utf8(clipped, 48);
    snprintf(out, cap, mkt_tr(MKT_S_FILTER_CHIP_FMT), mkt_tr(field_label), clipped);
}

static const char *option_label_by_id(const mkt_filter_option_list *list, long long id) {
    if (!list || id <= 0) return NULL;
    for (size_t i = 0; i < list->count; i++) {
        if (list->items[i].id == id) return list->items[i].label;
    }
    return NULL;
}

/* Row of active chips (search text and every filter) with a result count. */
static void library_active_filters(cui_ctx *ui, mkt_shell_state *state) {
    mkt_book_query *q = &state->query;
    bool has_text = mkt_book_query_has_text(q);
    int filter_count = mkt_book_query_filter_count(q);
    if (!has_text && filter_count == 0) return;

    cui_row(ui, .gap = 8, .align = CUI_ALIGN_END, .wrap = true, .width = CUI_FILL) {
        char display[300];
        if (has_text) {
            if (cui_button(ui, mkt_tr(MKT_S_FILTER_CLEAR_ALL), .variant = CUI_BUTTON_PRIMARY, .size = CUI_SIZE_SM,
                           .color = CUI_RGB(0xFFFFFF), .icon_right = CUI_ICON_X)) {
                (void)mkt_shell_set_search_text(state, "");
                library_reset_scrolls(ui);
            }
        }
        if (q->category_id != 0) {
            filter_chip_display(display, sizeof display, MKT_S_FILTER_CATEGORY,
                                category_label_for(state, q->category_id));
            if (filter_chip(ui, display, "category")) {
                (void)mkt_shell_set_filter(state, MKT_FILTER_CATEGORY, 0);
                library_reset_scrolls(ui);
            }
        }
        if (q->author_id != 0) {
            const char *value = option_label_by_id(&state->search_options.authors, q->author_id);
            filter_chip_display(display, sizeof display, MKT_S_FILTER_AUTHOR, value);
            if (filter_chip(ui, display, "author")) {
                (void)mkt_shell_set_filter(state, MKT_FILTER_AUTHOR, 0);
                library_reset_scrolls(ui);
            }
        }
        if (q->publisher_id != 0) {
            const char *value = option_label_by_id(&state->search_options.publishers, q->publisher_id);
            filter_chip_display(display, sizeof display, MKT_S_FILTER_PUBLISHER, value);
            if (filter_chip(ui, display, "publisher")) {
                (void)mkt_shell_set_filter(state, MKT_FILTER_PUBLISHER, 0);
                library_reset_scrolls(ui);
            }
        }
        if (q->tag_id != 0) {
            const char *value = option_label_by_id(&state->search_options.tags, q->tag_id);
            filter_chip_display(display, sizeof display, MKT_S_FILTER_TAG, value);
            if (filter_chip(ui, display, "tag")) {
                (void)mkt_shell_set_filter(state, MKT_FILTER_TAG, 0);
                library_reset_scrolls(ui);
            }
        }
        if (q->collection_id != 0) {
            const char *value =
                option_label_by_id(&state->search_options.collections, q->collection_id);
            filter_chip_display(display, sizeof display, MKT_S_FILTER_COLLECTION, value);
            if (filter_chip(ui, display, "collection")) {
                (void)mkt_shell_set_filter(state, MKT_FILTER_COLLECTION, 0);
                library_reset_scrolls(ui);
            }
        }
        if (q->format >= 0) {
            filter_chip_display(display, sizeof display, MKT_S_FILTER_FORMAT,
                                format_label(q->format));
            if (filter_chip(ui, display, "format")) {
                (void)mkt_shell_set_filter(state, MKT_FILTER_FORMAT, -1);
                library_reset_scrolls(ui);
            }
        }
        if (q->year != 0) {
            char year[16];
            snprintf(year, sizeof year, "%d", q->year);
            filter_chip_display(display, sizeof display, MKT_S_FILTER_YEAR, year);
            if (filter_chip(ui, display, "year")) {
                (void)mkt_shell_set_filter(state, MKT_FILTER_YEAR, 0);
                library_reset_scrolls(ui);
            }
        }
        if (q->country[0] != '\0') {
            filter_chip_display(display, sizeof display, MKT_S_FILTER_COUNTRY, q->country);
            if (filter_chip(ui, display, "country")) {
                (void)mkt_shell_set_country_filter(state, "");
                library_reset_scrolls(ui);
            }
        }
        if (q->reading_status != MKT_READING_STATUS_ANY) {
            filter_chip_display(display, sizeof display, MKT_S_FILTER_STATUS,
                                reading_status_filter_label(q->reading_status));
            if (filter_chip(ui, display, "status")) {
                (void)mkt_shell_set_filter(state, MKT_FILTER_READING_STATUS,
                                           MKT_READING_STATUS_ANY);
                library_reset_scrolls(ui);
            }
        }
        if (q->progress != MKT_PROGRESS_ANY) {
            filter_chip_display(display, sizeof display, MKT_S_FILTER_PROGRESS,
                                progress_filter_label(q->progress));
            if (filter_chip(ui, display, "progress")) {
                (void)mkt_shell_set_filter(state, MKT_FILTER_PROGRESS, MKT_PROGRESS_ANY);
                library_reset_scrolls(ui);
            }
        }
        if (!state->search_failed && !state->book_load_failed) {
            cui_spacer(ui);
            char count[128];
            snprintf(count, sizeof count, mkt_tr(MKT_S_SEARCH_RESULTS_FMT),
                     (int)state->books.count, (int)state->stats_total_books);
            cui_secondary(ui, count);

            /* Sort controls and the active-book actions menu, shown next to
             * the results count when a search or filter is active. */
            bool has_text = mkt_book_query_has_text(&state->query);
            int sort_count = has_text ? MKT_LIBRARY_SORT_COUNT : MKT_LIBRARY_SORT_COUNT - 1;
            const char *sort_items[MKT_LIBRARY_SORT_COUNT];
            for (int i = 0; i < sort_count; i++) sort_items[i] = mkt_tr(g_sort_label_ids[i]);
            int sort = (int)state->library_sort;
            if ((int)state->library_sort < 0 || state->library_sort >= MKT_LIBRARY_SORT_COUNT) sort = 0;
            if (!has_text && sort == MKT_LIBRARY_SORT_RELEVANCE) sort = 0;
            if (cui_select(ui, "library-sort", sort_items, sort_count, &sort,
                           .width = CUI_PX(170))) {
                (void)mkt_shell_set_library_sort(state, (mkt_library_sort)sort,
                                                 state->library_sort_ascending);
                library_reset_scrolls(ui);
            }
            const char *sort_tip = state->library_sort_ascending
                ? mkt_tr(MKT_S_LIBRARY_SORT_ASC) : mkt_tr(MKT_S_LIBRARY_SORT_DESC);
            if (cui_icon_button(ui, state->library_sort_ascending
                                        ? CUI_ICON_ARROW_UP : CUI_ICON_ARROW_DOWN,
                                .tooltip = sort_tip, .size = CUI_SIZE_SM,
                                .variant = CUI_BUTTON_OUTLINE)) {
                (void)mkt_shell_set_library_sort(state, state->library_sort,
                                                 !state->library_sort_ascending);
                library_reset_scrolls(ui);
            }
            long long active_id = active_library_book(state);
            cui_disabled_scope(ui, active_id == 0) {
                cui_menu(ui, mkt_tr(MKT_S_BOOK_ACTIONS_MENU), .icon = CUI_ICON_ELLIPSIS,
                         .icon_only = true, .variant = CUI_BUTTON_OUTLINE) {
                    book_action_items(ui, state, active_id);
                }
            }
        }
    }
}

static bool filter_category_select(cui_ctx *ui, mkt_shell_state *state) {
    int count = (int)state->cats.count + 2;
    const char **labels = malloc((size_t)count * sizeof *labels);
    if (!labels) return false;
    labels[0] = mkt_tr(MKT_S_FILTER_ANY);
    labels[1] = mkt_tr(MKT_S_CATEGORIES_UNCATEGORIZED);
    int sel = 0;
    if (state->query.category_id == -1) sel = 1;
    for (size_t i = 0; i < state->cats.count; i++) {
        labels[i + 2] = state->cats.items[i].rel_path;
        if (state->cats.items[i].id == state->query.category_id) sel = (int)i + 2;
    }
    int picked = sel;
    bool changed = cui_select(ui, "library-filter-category", labels, count, &picked,
                              .label = mkt_tr(MKT_S_FILTER_CATEGORY),
                              .placeholder = mkt_tr(MKT_S_FILTER_ANY),
                              .searchable = true, .width = CUI_FILL);
    if (changed) {
        long long value = 0;
        if (picked == 1) value = -1;
        else if (picked >= 2 && (size_t)(picked - 2) < state->cats.count) {
            value = state->cats.items[picked - 2].id;
        }
        (void)mkt_shell_set_filter(state, MKT_FILTER_CATEGORY, value);
    }
    free(labels);
    return changed;
}

static bool filter_entity_select(cui_ctx *ui, mkt_shell_state *state, const char *id,
                                 const char *label, const mkt_filter_option_list *options,
                                 mkt_filter_field field, long long current) {
    int count = (int)options->count + 1;
    const char **labels = malloc((size_t)count * sizeof *labels);
    if (!labels) return false;
    labels[0] = mkt_tr(MKT_S_FILTER_ANY);
    int sel = 0;
    for (size_t i = 0; i < options->count; i++) {
        labels[i + 1] = options->items[i].label;
        if (current != 0 && options->items[i].id == current) sel = (int)i + 1;
    }
    int picked = sel;
    bool changed = cui_select(ui, id, labels, count, &picked, .label = label,
                              .placeholder = mkt_tr(MKT_S_FILTER_ANY),
                              .searchable = true, .width = CUI_FILL);
    if (changed) {
        long long value = 0;
        if (picked >= 1 && (size_t)(picked - 1) < options->count) {
            value = options->items[picked - 1].id;
        }
        bool ok = mkt_shell_set_filter(state, field, value);
        changed = ok;
    }
    free(labels);
    return changed;
}

static bool filter_enum_select(cui_ctx *ui, mkt_shell_state *state, const char *id,
                               const char *label, const char *const *labels,
                               const long long *values, int count, long long current,
                               mkt_filter_field field) {
    int sel = 0;
    for (int i = 0; i < count; i++) {
        if (values[i] == current) sel = i;
    }
    int picked = sel;
    bool changed = cui_select(ui, id, labels, count, &picked, .label = label,
                              .width = CUI_FILL);
    if (changed && picked >= 0 && picked < count) {
        changed = mkt_shell_set_filter(state, field, values[picked]);
    }
    return changed;
}

static bool filter_country_select(cui_ctx *ui, mkt_shell_state *state) {
    const mkt_filter_option_list *options = &state->search_options.countries;
    int count = (int)options->count + 1;
    const char **labels = malloc((size_t)count * sizeof *labels);
    if (!labels) return false;
    labels[0] = mkt_tr(MKT_S_FILTER_ANY);
    int sel = 0;
    for (size_t i = 0; i < options->count; i++) {
        labels[i + 1] = options->items[i].label;
        if (state->query.country[0] != '\0' &&
            strcmp(options->items[i].label, state->query.country) == 0) {
            sel = (int)i + 1;
        }
    }
    int picked = sel;
    bool changed = cui_select(ui, "library-filter-country", labels, count, &picked,
                              .label = mkt_tr(MKT_S_FILTER_COUNTRY),
                              .placeholder = mkt_tr(MKT_S_FILTER_ANY),
                              .searchable = true, .width = CUI_FILL);
    if (changed) {
        const char *value = "";
        if (picked >= 1 && (size_t)(picked - 1) < options->count) {
            value = options->items[picked - 1].label;
        }
        changed = mkt_shell_set_country_filter(state, value);
    }
    free(labels);
    return changed;
}

static bool library_filters_popover(cui_ctx *ui, mkt_shell_state *state) {
    bool changed = false;
    const char *format_items[5];
    long long format_values[5];
    format_items[0] = mkt_tr(MKT_S_FILTER_ANY);
    format_values[0] = -1;
    for (int i = 0; i < 4; i++) {
        format_items[i + 1] = format_label(i);
        format_values[i + 1] = i;
    }
    const char *status_items[MKT_READING_STATUS_COUNT + 1];
    long long status_values[MKT_READING_STATUS_COUNT + 1];
    int status_count = 0;
    status_items[status_count] = mkt_tr(MKT_S_FILTER_ANY);
    status_values[status_count++] = MKT_READING_STATUS_ANY;
    for (int s = MKT_READING_STATUS_UNSET; s < MKT_READING_STATUS_COUNT; s++) {
        status_items[status_count] = reading_status_filter_label(s);
        status_values[status_count++] = s;
    }
    const char *progress_items[MKT_PROGRESS_COUNT + 1];
    long long progress_values[MKT_PROGRESS_COUNT + 1];
    int progress_count = 0;
    progress_items[progress_count] = mkt_tr(MKT_S_FILTER_ANY);
    progress_values[progress_count++] = MKT_PROGRESS_ANY;
    for (int p = MKT_PROGRESS_NOT_STARTED; p < MKT_PROGRESS_COUNT; p++) {
        progress_items[progress_count] = progress_filter_label(p);
        progress_values[progress_count++] = p;
    }

    cui_label(ui, mkt_tr(MKT_S_FILTERS_TITLE));
    cui_secondary(ui, mkt_tr(MKT_S_FILTERS_HINT));
    cui_scroll(ui, .id = "library-filters-scroll", .width = CUI_FILL,
               .height = CUI_PX(312), .gap = 8) {
        cui_box(ui, .dir = CUI_GRID, .columns = 2, .min_column_width = 170, .gap = 10,
                .width = CUI_FILL) {
            changed |= filter_category_select(ui, state);
            changed |= filter_entity_select(ui, state, "library-filter-author",
                mkt_tr(MKT_S_FILTER_AUTHOR), &state->search_options.authors,
                MKT_FILTER_AUTHOR, state->query.author_id);
            changed |= filter_entity_select(ui, state, "library-filter-publisher",
                mkt_tr(MKT_S_FILTER_PUBLISHER), &state->search_options.publishers,
                MKT_FILTER_PUBLISHER, state->query.publisher_id);
            changed |= filter_entity_select(ui, state, "library-filter-tag",
                mkt_tr(MKT_S_FILTER_TAG), &state->search_options.tags,
                MKT_FILTER_TAG, state->query.tag_id);
            changed |= filter_entity_select(ui, state, "library-filter-collection",
                mkt_tr(MKT_S_FILTER_COLLECTION), &state->search_options.collections,
                MKT_FILTER_COLLECTION, state->query.collection_id);
            changed |= filter_enum_select(ui, state, "library-filter-format",
                mkt_tr(MKT_S_FILTER_FORMAT), format_items, format_values, 5,
                state->query.format, MKT_FILTER_FORMAT);
            changed |= filter_entity_select(ui, state, "library-filter-year",
                mkt_tr(MKT_S_FILTER_YEAR), &state->search_options.years,
                MKT_FILTER_YEAR, state->query.year);
            changed |= filter_country_select(ui, state);
            changed |= filter_enum_select(ui, state, "library-filter-status",
                mkt_tr(MKT_S_FILTER_STATUS), status_items, status_values, status_count,
                state->query.reading_status, MKT_FILTER_READING_STATUS);
            changed |= filter_enum_select(ui, state, "library-filter-progress",
                mkt_tr(MKT_S_FILTER_PROGRESS), progress_items, progress_values,
                progress_count, state->query.progress, MKT_FILTER_PROGRESS);
        }
    }
    cui_row(ui, .gap = 8, .justify = CUI_JUSTIFY_END, .width = CUI_FILL) {
        if (mkt_book_query_is_active(&state->query)) {
            if (cui_button(ui, mkt_tr(MKT_S_FILTER_CLEAR_ALL), .icon = CUI_ICON_X,
                           .variant = CUI_BUTTON_OUTLINE, .size = CUI_SIZE_SM)) {
                (void)mkt_shell_clear_library_query(state);
                changed = true;
            }
        }
        if (cui_button(ui, mkt_tr(MKT_S_FILTERS_DONE), .variant = CUI_BUTTON_PRIMARY,
                       .size = CUI_SIZE_SM)) {
            cui_popover_close(ui, "library-filters");
        }
    }
    return changed;
}

/* Shaped display helper defined with the metadata editor. */
static bool metadata_has_rtl(const char *text);

/* Shaped search field. CUI text fields draw unshaped LTR text, so the Library
 * search box is a focusable canvas. Its paint callback draws shaped static text
 * (connected Arabic, right-to-left), and an input hook edits search_text. */
typedef struct mkt_search_paint {
    const char *text;
    const char *placeholder;
    size_t cursor, anchor;
    bool hovered;
    cui_id id;
} mkt_search_paint;

static size_t search_utf8_next(const char *s, size_t at) {
    if (!s || !s[at]) return at;
    at++;
    while (s[at] && ((unsigned char)s[at] & 0xC0) == 0x80) at++;
    return at;
}

static size_t search_utf8_prev(const char *s, size_t at) {
    if (!s || at == 0) return 0;
    at--;
    while (at > 0 && ((unsigned char)s[at] & 0xC0) == 0x80) at--;
    return at;
}

/* One editable search buffer: the Library search and the category page search
 * each own their own fields on mkt_shell_state and bind them to this view. */
typedef struct search_box {
    char *text;
    size_t *cursor;
    size_t *anchor;
    bool *dirty;
    bool *submit;
    bool *pending;
    double *edit_time;
} search_box;

static search_box library_search_box(mkt_shell_state *state) {
    search_box box;
    box.text = state->search_text;
    box.cursor = &state->search_cursor;
    box.anchor = &state->search_anchor;
    box.dirty = &state->search_field_dirty;
    box.submit = &state->search_field_submit;
    box.pending = &state->search_pending;
    box.edit_time = &state->search_edit_time;
    return box;
}

static search_box category_search_box(mkt_shell_state *state) {
    search_box box;
    box.text = state->category_search_text;
    box.cursor = &state->category_search_cursor;
    box.anchor = &state->category_search_anchor;
    box.dirty = &state->category_search_field_dirty;
    box.submit = &state->category_search_field_submit;
    box.pending = &state->category_search_pending;
    box.edit_time = &state->category_search_edit_time;
    return box;
}

static search_box tag_name_box(mkt_shell_state *state) {
    search_box box;
    box.text = state->dialog_input;
    box.cursor = &state->tag_name_cursor;
    box.anchor = &state->tag_name_anchor;
    box.dirty = &state->tag_name_field_dirty;
    box.submit = &state->tag_name_field_submit;
    box.pending = &state->search_pending;
    box.edit_time = &state->search_edit_time;
    return box;
}

static search_box collection_name_box(mkt_shell_state *state) {
    search_box box;
    box.text = state->collection_dialog_input;
    box.cursor = &state->collection_name_cursor;
    box.anchor = &state->collection_name_anchor;
    box.dirty = &state->collection_name_field_dirty;
    box.submit = &state->collection_name_field_submit;
    box.pending = &state->search_pending;
    box.edit_time = &state->search_edit_time;
    return box;
}

static search_box reading_list_name_box(mkt_shell_state *state) {
    search_box box;
    box.text = state->reading_list_dialog_input;
    box.cursor = &state->reading_list_name_cursor;
    box.anchor = &state->reading_list_name_anchor;
    box.dirty = &state->reading_list_name_field_dirty;
    box.submit = &state->reading_list_name_field_submit;
    box.pending = &state->search_pending;
    box.edit_time = &state->search_edit_time;
    return box;
}

static void search_selection(const search_box *box, size_t *start, size_t *end) {
    size_t len = strlen(box->text);
    size_t a = *box->anchor <= len ? *box->anchor : len;
    size_t b = *box->cursor <= len ? *box->cursor : len;
    *start = a < b ? a : b;
    *end = a < b ? b : a;
}

static void search_delete_range(const search_box *box, size_t start, size_t end) {
    size_t len = strlen(box->text);
    if (start > len) start = len;
    if (end > len) end = len;
    if (end <= start) return;
    memmove(box->text + start, box->text + end, len - end + 1);
    *box->cursor = start;
    *box->anchor = start;
    *box->dirty = true;
}

static void search_insert_utf8(const search_box *box, const char *text) {
    if (!text) return;
    size_t sel_start, sel_end;
    search_selection(box, &sel_start, &sel_end);
    if (sel_end > sel_start) search_delete_range(box, sel_start, sel_end);
    size_t len = strlen(box->text);
    size_t at = *box->cursor <= len ? *box->cursor : len;
    const size_t cap = MKT_SEARCH_TEXT_CAP;
    for (size_t i = 0; text[i];) {
        unsigned char c = (unsigned char)text[i];
        if (c < 0x20 || c == 0x7F) { i++; continue; }
        size_t step = search_utf8_next(text, i) - i;
        if (len + step >= cap) break;
        memmove(box->text + at + step, box->text + at, len - at + 1);
        memcpy(box->text + at, text + i, step);
        at += step;
        len += step;
        i += step;
        *box->cursor = at;
        *box->anchor = at;
        *box->dirty = true;
    }
}

static bool search_copy_selection(cui_ctx *ui, const search_box *box) {
    size_t start, end;
    search_selection(box, &start, &end);
    if (end <= start) return false;
    size_t n = end - start;
    char *buf = malloc(n + 1);
    if (!buf) return true;
    memcpy(buf, box->text + start, n);
    buf[n] = '\0';
    cui_set_clipboard_text(ui, buf);
    free(buf);
    return true;
}

static bool search_field_has_focus(cui_ctx *ui, const mkt_shell_state *state) {
    if (!state->search_field_active || state->search_field_id == 0) return false;
    if (state->page != MKT_PAGE_LIBRARY || state->category_page_open ||
        state->dialog != MKT_DIALOG_NONE) {
        return false;
    }
    return cui_window_focused(ui) && cui_focused_id(ui) == state->search_field_id;
}

static bool category_search_field_has_focus(cui_ctx *ui, const mkt_shell_state *state) {
    if (!state->category_search_field_active || state->category_search_field_id == 0)
        return false;
    if (!state->category_page_open || state->dialog != MKT_DIALOG_NONE) return false;
    if (state->page != MKT_PAGE_LIBRARY && state->page != MKT_PAGE_CATEGORIES) return false;
    return cui_window_focused(ui) && cui_focused_id(ui) == state->category_search_field_id;
}

static bool tag_name_field_has_focus(cui_ctx *ui, const mkt_shell_state *state) {
    if (!state->tag_name_field_active || state->tag_name_field_id == 0)
        return false;
    if (state->dialog != MKT_DIALOG_NEW_TAG && state->dialog != MKT_DIALOG_RENAME_TAG)
        return false;
    return cui_window_focused(ui) && cui_focused_id(ui) == state->tag_name_field_id;
}

static bool collection_name_field_has_focus(cui_ctx *ui, const mkt_shell_state *state) {
    if (!state->collection_name_field_active || state->collection_name_field_id == 0)
        return false;
    if (state->dialog != MKT_DIALOG_NEW_COLLECTION && state->dialog != MKT_DIALOG_RENAME_COLLECTION)
        return false;
    return cui_window_focused(ui) && cui_focused_id(ui) == state->collection_name_field_id;
}

static bool reading_list_name_field_has_focus(cui_ctx *ui, const mkt_shell_state *state) {
    if (!state->reading_list_name_field_active || state->reading_list_name_field_id == 0)
        return false;
    if (state->dialog != MKT_DIALOG_NEW_READING_LIST && state->dialog != MKT_DIALOG_RENAME_READING_LIST)
        return false;
    return cui_window_focused(ui) && cui_focused_id(ui) == state->reading_list_name_field_id;
}

static bool search_input_hook(cui_ctx *ui, const cui_input_event *event, void *user) {
    mkt_shell_state *state = user;
    if (!state || !event) return false;
    search_box box;
    if (search_field_has_focus(ui, state)) box = library_search_box(state);
    else if (category_search_field_has_focus(ui, state)) box = category_search_box(state);
    else if (tag_name_field_has_focus(ui, state)) box = tag_name_box(state);
    else if (collection_name_field_has_focus(ui, state)) box = collection_name_box(state);
    else if (reading_list_name_field_has_focus(ui, state)) box = reading_list_name_box(state);
    else return false;
    if (event->kind == CUI_INPUT_TEXT) {
        search_insert_utf8(&box, event->text);
        return true;
    }
    if (event->kind != CUI_INPUT_KEY || !event->down) return false;
    size_t len = strlen(box.text);
    if (*box.cursor > len) *box.cursor = len;
    if (*box.anchor > len) *box.anchor = len;
    bool shift = (event->mods & CUI_MOD_SHIFT) != 0;
    bool primary = (event->mods & CUI_MOD_PRIMARY) != 0;
    if (primary) {
        switch (event->key) {
        case CUI_KEY_A:
            *box.anchor = 0;
            *box.cursor = len;
            return true;
        case CUI_KEY_C:
            search_copy_selection(ui, &box);
            return true;
        case CUI_KEY_X: {
            size_t start, end;
            search_selection(&box, &start, &end);
            if (end > start) {
                search_copy_selection(ui, &box);
                search_delete_range(&box, start, end);
            }
            return true;
        }
        case CUI_KEY_V: {
            const char *clip = cui_get_clipboard_text(ui);
            if (clip && clip[0]) search_insert_utf8(&box, clip);
            return true;
        }
        default:
            return false;
        }
    }
    size_t sel_start, sel_end;
    search_selection(&box, &sel_start, &sel_end);
    switch (event->key) {
    case CUI_KEY_LEFT:
        if (!shift && sel_end > sel_start) *box.cursor = sel_start;
        else if (*box.cursor > 0) *box.cursor = search_utf8_prev(box.text, *box.cursor);
        if (!shift) *box.anchor = *box.cursor;
        return true;
    case CUI_KEY_RIGHT:
        if (!shift && sel_end > sel_start) *box.cursor = sel_end;
        else if (*box.cursor < len) *box.cursor = search_utf8_next(box.text, *box.cursor);
        if (!shift) *box.anchor = *box.cursor;
        return true;
    case CUI_KEY_HOME:
        *box.cursor = 0;
        if (!shift) *box.anchor = 0;
        return true;
    case CUI_KEY_END:
        *box.cursor = len;
        if (!shift) *box.anchor = len;
        return true;
    case CUI_KEY_BACKSPACE:
        if (sel_end > sel_start) search_delete_range(&box, sel_start, sel_end);
        else if (*box.cursor > 0) {
            search_delete_range(&box, search_utf8_prev(box.text, *box.cursor), *box.cursor);
        }
        return true;
    case CUI_KEY_DELETE:
        if (sel_end > sel_start) search_delete_range(&box, sel_start, sel_end);
        else if (*box.cursor < len) {
            search_delete_range(&box, *box.cursor, search_utf8_next(box.text, *box.cursor));
        }
        return true;
    case CUI_KEY_ENTER:
        *box.submit = true;
        return true;
    case CUI_KEY_SPACE:
        return true; /* the text event inserts the space */
    default:
        return false;
    }
}

static float search_text_width(cui_ctx *ui, const char *text, size_t len) {
    return cui_measure_text(ui, CUI_FONT_BODY, 14, text, (int)len).width;
}

static void paint_search_field(cui_ctx *ui, cui_rect r, void *user) {
    const mkt_search_paint *p = user;
    bool focused = cui_focused_id(ui) == p->id;
    bool ring = focused && cui_focus_visible(ui, p->id);
    if (p->hovered) cui_set_cursor(ui, CUI_CURSOR_TEXT);
    cui_draw_rect_border(ui, r, CUI_CORNERS(8), CUI_COLOR_SURFACE,
                         focused ? CUI_COLOR_ACCENT : CUI_COLOR_BORDER,
                         ring ? 2.0f : 1.0f);
    cui_rect icon = { r.x + 10.0f, r.y + (r.h - 16.0f) * 0.5f, 16.0f, 16.0f };
    cui_draw_icon(ui, CUI_ICON_SEARCH, icon, 14.0f, CUI_COLOR_TEXT_MUTED);

    const char *text = p->text ? p->text : "";
    size_t len = strlen(text);
    bool rtl = metadata_has_rtl(text);
    float left = r.x + 34.0f;
    float right = r.x + r.w - (len ? 34.0f : 12.0f);
    if (right < left) right = left;
    float ty = r.y + (r.h - 20.0f) * 0.5f;
    cui_push_clip(ui, (cui_rect){left, r.y, right - left, r.h});
    if (len == 0) {
        if (p->placeholder && p->placeholder[0]) {
            cui_draw_text(ui, CUI_FONT_BODY, 14, (cui_vec2){left, ty},
                          CUI_COLOR_TEXT_MUTED, p->placeholder, -1);
        }
    } else {
        float full_w = search_text_width(ui, text, len);
        size_t a = p->anchor <= len ? p->anchor : len;
        size_t b = p->cursor <= len ? p->cursor : len;
        if (a != b) {
            size_t s = a < b ? a : b;
            size_t e = a < b ? b : a;
            float ws = search_text_width(ui, text, s);
            float we = search_text_width(ui, text, e);
            float xa = rtl ? right - we : left + ws;
            float xb = rtl ? right - ws : left + we;
            if (xb > xa) {
                cui_draw_rect(ui, (cui_rect){xa, r.y + 7.0f, xb - xa, r.h - 14.0f},
                              CUI_CORNERS(3), CUI_COLOR_ACCENT_SUBTLE);
            }
        }
        float tx = rtl ? right - full_w : left;
        cui_draw_text(ui, CUI_FONT_BODY, 14, (cui_vec2){tx, ty},
                      CUI_COLOR_FOREGROUND, text, -1);
        if (focused) {
            float cw = search_text_width(ui, text, b);
            float cx = rtl ? right - cw : left + cw;
            cui_draw_rect(ui, (cui_rect){cx - 0.75f, r.y + 8.0f, 1.5f, r.h - 16.0f},
                          CUI_CORNERS(0.75f), CUI_COLOR_FOREGROUND);
        }
    }
    cui_pop_clip(ui);
    if (len > 0) {
        cui_rect clear = { r.x + r.w - 30.0f, r.y + (r.h - 16.0f) * 0.5f, 16.0f, 16.0f };
        cui_draw_icon(ui, CUI_ICON_X, clear, 14.0f, CUI_COLOR_TEXT_MUTED);
    }
}

/* Result of the shared shaped search canvas. */
typedef struct search_canvas_result {
    bool clicked;
    bool clear_clicked;
    float mouse_x;
    float rect_w;
    uint32_t id;
} search_canvas_result;

static search_canvas_result shaped_search_canvas(cui_ctx *ui, const char *id_str,
                                                 const char *text, const char *placeholder,
                                                 size_t cursor, size_t anchor) {
    search_canvas_result out;
    memset(&out, 0, sizeof out);
    cui_id sid = cui_make_id(ui, id_str);
    mkt_search_paint paint;
    memset(&paint, 0, sizeof paint);
    paint.text = text;
    paint.placeholder = placeholder;
    paint.cursor = cursor;
    paint.anchor = anchor;
    paint.id = sid;
    cui_canvas_result c = cui_canvas_ex(ui, id_str, CUI_FILL, CUI_PX(34),
                                        paint_search_field, &paint, sizeof paint,
                                        &(cui_canvas_opts){
                                            .focusable = true,
                                            .component_input = true
                                        });
    out.id = (uint32_t)cui_last_id(ui);
    out.clicked = c.clicked;
    out.clear_clicked = c.clicked && text && text[0] != '\0' && c.mouse.x > c.rect.w - 34.0f;
    out.mouse_x = c.mouse.x;
    out.rect_w = c.rect.w;
    return out;
}

static size_t search_cursor_for_x(cui_ctx *ui, const char *text, float x_rel, float field_w) {
    size_t len = text ? strlen(text) : 0;
    if (len == 0) return 0;
    bool rtl = metadata_has_rtl(text);
    float left = 34.0f;
    float right = field_w - 34.0f;
    if (right < left) right = left;
    size_t best = 0;
    float best_d = 1e9f;
    for (size_t k = 0; k <= len; k = search_utf8_next(text, k)) {
        float w = search_text_width(ui, text, k);
        float cx = rtl ? right - w : left + w;
        float d = cx > x_rel ? cx - x_rel : x_rel - cx;
        if (d < best_d) { best_d = d; best = k; }
        if (k == len) break;
    }
    return best;
}

/* Search field (debounced), Filters button with its popover, Clear all, and
 * the active chips row. Rendered above the library browser. */
static void library_search_bar(cui_ctx *ui, mkt_shell_state *state) {
    double now = cui_time(ui);
    if (state->search_field_submit || state->search_field_dirty) {
        bool submit = state->search_field_submit;
        state->search_field_submit = false;
        state->search_field_dirty = false;
        bool immediate = submit || !text_has_tokens(state->search_text);
        if (immediate) {
            (void)apply_search_text_now(state, state->search_text);
            state->search_pending = false;
            library_reset_scrolls(ui);
        } else {
            state->search_pending = true;
            state->search_edit_time = now;
            cui_request_wakeup(ui, (float)MKT_SEARCH_DEBOUNCE);
        }
    }
    if (state->search_pending && now - state->search_edit_time >= MKT_SEARCH_DEBOUNCE) {
        (void)apply_search_text_now(state, state->search_text);
        library_reset_scrolls(ui);
    }
    if (state->search_pending) {
        double remaining = MKT_SEARCH_DEBOUNCE - (now - state->search_edit_time);
        cui_request_wakeup(ui, (float)(remaining > 0.0 ? remaining : 0.01));
    }
    size_t tlen = strlen(state->search_text);
    if (state->search_cursor > tlen) state->search_cursor = tlen;
    if (state->search_anchor > tlen) state->search_anchor = tlen;

    cui_row(ui, .gap = 8, .align = CUI_ALIGN_END, .wrap = true, .width = CUI_FILL) {
        cui_box(ui, .width = CUI_GROW(1), .min_width = 220) {
            cui_column(ui, .gap = 4, .width = CUI_FILL) {
                cui_label(ui, mkt_tr(MKT_S_SEARCH_LABEL));
                search_canvas_result c = shaped_search_canvas(
                    ui, "library-search", state->search_text,
                    mkt_tr(MKT_S_SEARCH_PLACEHOLDER), state->search_cursor, state->search_anchor);
                state->search_field_id = c.id;
                state->search_field_active = true;
                if (c.clear_clicked) {
                    state->search_text[0] = '\0';
                    state->search_cursor = 0;
                    state->search_anchor = 0;
                    state->search_field_dirty = true;
                } else if (c.clicked) {
                    size_t pos = search_cursor_for_x(ui, state->search_text, c.mouse_x, c.rect_w);
                    state->search_cursor = pos;
                    state->search_anchor = pos;
                }
            }
        }
        int fcount = mkt_book_query_filter_count(&state->query);
        char flabel[80];
        if (fcount > 0) {
            snprintf(flabel, sizeof flabel, mkt_tr(MKT_S_FILTERS_BUTTON_COUNT_FMT), fcount);
        } else {
            snprintf(flabel, sizeof flabel, "%s", mkt_tr(MKT_S_FILTERS_BUTTON));
        }
        if (cui_button(ui, flabel, .icon = CUI_ICON_FILTER, .variant = CUI_BUTTON_OUTLINE,
                       .size = CUI_SIZE_SM)) {
            cui_popover_toggle(ui, "library-filters");
        }
        cui_popover(ui, "library-filters", .placement = CUI_PLACE_BOTTOM_END,
                    .width = 460, .gap = 8) {
            if (library_filters_popover(ui, state)) library_reset_scrolls(ui);
        }
    }
    library_active_filters(ui, state);
}

/* Search bar on the category page (and every sub-category page). Filters only
 * the books of the open category and its sub-categories by title, filename,
 * author, publisher, year, or format. Its buffer is independent of the
 * Library search and resets when another category page opens or it closes. */
static void render_book_grid(cui_ctx *ui, mkt_shell_state *state, const mkt_book_list *books, const size_t *order) {
    if (!state->has_root || !state->root_valid || !state->db) return;
    if (!books || books->count == 0) return;
    float avail = cui_viewport_size(ui).x - 240.0f - 48.0f;
    if (avail < 180.0f) avail = 180.0f;
    int cols = (int)((avail + 8.0f) / (188.0f));
    if (cols < 1) cols = 1;
    int n = (int)books->count;
    cui_column(ui, .width = CUI_PX(avail), .gap = 8) {
        for (int i = 0; i < n; i += cols) {
            cui_row(ui, .gap = 8) {
                for (int c = 0; c < cols && i + c < n; c++) {
                    const mkt_book_list_item *book = ordered_book_in(books, order, (size_t)(i + c), NULL);
                    if (!book) continue;
                    mkt_book_card_data card;
                    memset(&card, 0, sizeof card);
                    card.title = book_title_text(book);
                    card.author = book->author;
                    card.format = format_label(format_index(book->format));
                    card.missing = book->missing;
                    card.selected = book->id == state->focused_book_id;
                    card.cover = mkt_cover_cache_get(ui, &state->cover_cache, book->id, book->cover_path);
                    if (state->db) {
                        int reading_status = MKT_READING_STATUS_UNSET;
                        if (mkt_repo_reading_status_get(state->db, book->id, &reading_status) == MKT_OK &&
                            reading_status != MKT_READING_STATUS_UNSET &&
                            reading_status != MKT_READING_STATUS_ANY) {
                            card.status = reading_status_filter_label(reading_status);
                        }
                    }
                    cui_push_id_int(ui, (int)book->id);
                    cui_box(ui, .width = CUI_PX(180)) {
                        bool clicked = mkt_book_card(ui, &card);
                        if (cui_focus_visible(ui, cui_last_id(ui))) {
                            state->focused_book_id = book->id;
                        }
                        if (clicked) {
                            double now = cui_time(ui);
                            if (state->last_clicked_book_id == book->id &&
                                (now - state->last_click_time) <= 0.4) {
                                open_book_from_view(state, book->id);
                                state->last_clicked_book_id = 0;
                            } else {
                                state->focused_book_id = book->id;
                                state->last_clicked_book_id = book->id;
                                state->last_click_time = now;
                            }
                        }
                        book_context_menu(ui, state, book->id);
                    }
                    cui_pop_id(ui);
                }
            }
        }
    }
}

static void category_search_bar(cui_ctx *ui, mkt_shell_state *state) {
    double now = cui_time(ui);
    if (state->category_search_field_submit || state->category_search_field_dirty) {
        bool submit = state->category_search_field_submit;
        state->category_search_field_submit = false;
        state->category_search_field_dirty = false;
        bool immediate = submit || !text_has_tokens(state->category_search_text);
        if (immediate) {
            state->category_search_pending = false;
            category_page_load(state);
            library_reset_scrolls(ui);
        } else {
            state->category_search_pending = true;
            state->category_search_edit_time = now;
            cui_request_wakeup(ui, (float)MKT_SEARCH_DEBOUNCE);
        }
    }
    if (state->category_search_pending &&
        now - state->category_search_edit_time >= MKT_SEARCH_DEBOUNCE) {
        state->category_search_pending = false;
        category_page_load(state);
        library_reset_scrolls(ui);
    }
    if (state->category_search_pending) {
        double remaining = MKT_SEARCH_DEBOUNCE - (now - state->category_search_edit_time);
        cui_request_wakeup(ui, (float)(remaining > 0.0 ? remaining : 0.01));
    }
    size_t tlen = strlen(state->category_search_text);
    if (state->category_search_cursor > tlen) state->category_search_cursor = tlen;
    if (state->category_search_anchor > tlen) state->category_search_anchor = tlen;

    cui_row(ui, .gap = 8, .align = CUI_ALIGN_END, .wrap = true, .width = CUI_FILL) {
        cui_box(ui, .width = CUI_GROW(1), .min_width = 220) {
            cui_column(ui, .gap = 4, .width = CUI_FILL) {
                cui_label(ui, mkt_tr(MKT_S_CATEGORY_SEARCH_LABEL));
                search_canvas_result c = shaped_search_canvas(
                    ui, "category-search", state->category_search_text,
                    mkt_tr(MKT_S_CATEGORY_SEARCH_PLACEHOLDER), state->category_search_cursor,
                    state->category_search_anchor);
                state->category_search_field_id = c.id;
                state->category_search_field_active = true;
                if (c.clear_clicked) {
                    state->category_search_text[0] = '\0';
                    state->category_search_cursor = 0;
                    state->category_search_anchor = 0;
                    state->category_search_field_dirty = true;
                } else if (c.clicked) {
                    size_t pos = search_cursor_for_x(ui, state->category_search_text, c.mouse_x,
                                                     c.rect_w);
                    state->category_search_cursor = pos;
                    state->category_search_anchor = pos;
                }
            }
        }
        if (tlen > 0) {
            if (cui_button(ui, mkt_tr(MKT_S_CATEGORY_SEARCH_CLEAR), .icon = CUI_ICON_X,
                           .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM)) {
                (void)mkt_shell_set_category_search_text(state, "");
                library_reset_scrolls(ui);
            }
        }
    }
}

static void library_loading(cui_ctx *ui) {
    cui_column(ui, .gap = 10, .width = CUI_FILL) {
        cui_label(ui, mkt_tr(MKT_S_LIBRARY_LOADING));
        cui_skeleton_group(ui, .dither = true, .gap = 10) {
            for (int i = 0; i < 5; i++) {
                cui_row(ui, .gap = 12, .align = CUI_ALIGN_CENTER, .width = CUI_FILL) {
                    cui_skeleton(ui, CUI_PX(44), 58);
                    cui_column(ui, .gap = 8, .width = CUI_FILL) {
                        cui_skeleton(ui, CUI_PCT(55), 14);
                        cui_skeleton(ui, CUI_PCT(32), 11);
                    }
                }
            }
        }
    }
}

static const mkt_category *find_category(const mkt_shell_state *state, long long id);
static bool category_has_children(const mkt_shell_state *state, long long id);
static size_t category_book_count(const mkt_shell_state *state, long long id);
static void open_new_category_dialog(mkt_shell_state *state);
static void open_rename_category_dialog(mkt_shell_state *state);
static void open_delete_category_dialog(mkt_shell_state *state);

/* A clickable category tile used by the Categories grid and the category
 * page's sub-category section. Clicking the tile itself, or its Open category
 * button, opens that category's page. Its context menu offers the category
 * actions for that tile. */
typedef enum category_tile_action_kind {
    MKT_CATEGORY_ACTION_NONE = 0,
    MKT_CATEGORY_ACTION_OPEN,
    MKT_CATEGORY_ACTION_NEW_INSIDE,
    MKT_CATEGORY_ACTION_RENAME,
    MKT_CATEGORY_ACTION_DELETE
} category_tile_action_kind;

typedef struct category_tile_action {
    category_tile_action_kind kind;
    long long id;
} category_tile_action;

static bool run_category_card_action(mkt_shell_state *state,
                                     const category_tile_action *action) {
    switch (action->kind) {
    case MKT_CATEGORY_ACTION_NEW_INSIDE:
        state->selected_id = action->id;
        open_new_category_dialog(state);
        return true;
    case MKT_CATEGORY_ACTION_RENAME:
        state->selected_id = action->id;
        open_rename_category_dialog(state);
        return true;
    case MKT_CATEGORY_ACTION_DELETE:
        state->selected_id = action->id;
        open_delete_category_dialog(state);
        return true;
    default:
        return false;
    }
}

/* Context menu items for one category card. Uncategorized (id 0) is not a
 * folder, so it offers Open and New Category (at the root); Rename and Delete
 * are disabled. Real category folders offer Open, New sub-category, Rename,
 * and Delete. */
static void category_card_menu_items(cui_ctx *ui, mkt_shell_state *state, long long id,
                                     category_tile_action *action) {
    bool is_category = id != 0 && find_category(state, id) != NULL;
    if (cui_menu_item(ui, mkt_tr(MKT_S_CATEGORY_OPEN), .icon = CUI_ICON_FOLDER_OPEN)) {
        action->kind = MKT_CATEGORY_ACTION_OPEN;
        action->id = id;
    }
    cui_menu_separator(ui);
    if (cui_menu_item(ui, mkt_tr(is_category ? MKT_S_CATEGORY_NEW_SUBCATEGORY
                                             : MKT_S_CATEGORIES_NEW),
                      .icon = CUI_ICON_PLUS)) {
        action->kind = MKT_CATEGORY_ACTION_NEW_INSIDE;
        action->id = id;
    }
    if (cui_menu_item(ui, mkt_tr(MKT_S_CATEGORIES_RENAME), .icon = CUI_ICON_PENCIL,
                      .disabled = !is_category)) {
        action->kind = MKT_CATEGORY_ACTION_RENAME;
        action->id = id;
    }
    cui_menu_separator(ui);
    if (cui_menu_item(ui, mkt_tr(MKT_S_CATEGORIES_DELETE), .icon = CUI_ICON_TRASH_2,
                      .danger = true, .disabled = !is_category)) {
        action->kind = MKT_CATEGORY_ACTION_DELETE;
        action->id = id;
    }
}

static void category_tile(cui_ctx *ui, mkt_shell_state *state, long long id,
                          const char *name, const char *subtitle, size_t count,
                          category_tile_action *action) {
    char card_id[64];
    snprintf(card_id, sizeof card_id, "category-tile-%lld", id);
    char count_line[96];
    snprintf(count_line, sizeof count_line, mkt_tr(MKT_S_CATEGORY_COUNT_FMT), (int)count);
    bool clicked = cui_card_begin(ui, &(cui_card_opts){
        .id = card_id,
        .pad = 14,
        .gap = 6,
        .min_width = 180,
        .hoverable = true,
        .selected = state->selected_id == id
    });
    /* The card body is the context-menu anchor for right clicks on the tile
     * surface; the menu must be opened while the card is the last component. */
    char context_id[64];
    snprintf(context_id, sizeof context_id, "category-context-%lld", id);
    cui_context_menu(ui, context_id) {
        category_card_menu_items(ui, state, id, action);
    }
    /* Give every tile's controls their own id scope so repeated labels such
     * as "Open category" do not share hover/focus state across tiles. */
    cui_push_id_int(ui, (int)id);
    cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER, .width = CUI_FILL) {
        cui_icon(ui, id == 0 ? CUI_ICON_INBOX : CUI_ICON_FOLDER, 18.0f, CUI_COLOR_ACCENT);
        cui_text(ui, name, .font = CUI_FONT_MEDIUM, .nowrap = true, .width = CUI_FILL);
    }
    if (subtitle && subtitle[0] != '\0') cui_muted(ui, subtitle);
    cui_secondary(ui, count_line);
    bool button_open = cui_button(ui, mkt_tr(MKT_S_CATEGORY_OPEN), .icon = CUI_ICON_FOLDER_OPEN,
                                  .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM,
                                  .width = CUI_FILL);
    /* Right clicks over the button use a separate menu anchored to it, so the
     * same actions are available anywhere on the card. */
    char button_context_id[80];
    snprintf(button_context_id, sizeof button_context_id, "category-context-open-%lld", id);
    cui_context_menu(ui, button_context_id) {
        category_card_menu_items(ui, state, id, action);
    }
    cui_pop_id(ui);
    cui_card_end(ui);
    state->built_categories++;
    if (clicked || button_open) {
        state->selected_id = id;
        action->kind = MKT_CATEGORY_ACTION_OPEN;
        action->id = id;
    }
}

/* Category page: one folder's books, with its sub-categories at the top for
 * navigation. Opened from the Categories page. */
static void category_page(cui_ctx *ui, mkt_shell_state *state) {
    state->built_books = 0;
    if (!state->has_root || !state->root_valid || !state->db) return;
    long long page_id = state->category_page_id;
    int nav_action = 0; /* 1 return to the view list, 2 open another category */
    long long nav_id = 0;
    /* The category page replaces the content of the page it was opened from:
     * Categories when navigated from a category card, Library when opened
     * through mkt_shell_open_category_page from the Library page. */
    bool from_categories = state->page == MKT_PAGE_CATEGORIES;
    const char *scroll_id = from_categories ? "categories-scroll" : "library-scroll";

    const char *crumbs[24];
    long long crumb_ids[24];
    int crumb_count = 0;
    crumbs[crumb_count] = mkt_tr(from_categories ? MKT_S_NAV_CATEGORIES : MKT_S_NAV_LIBRARY);
    crumb_ids[crumb_count++] = -1;
    if (page_id == 0) {
        crumbs[crumb_count] = mkt_tr(MKT_S_CATEGORIES_UNCATEGORIZED);
        crumb_ids[crumb_count++] = 0;
    } else {
        long long chain[22];
        int depth = 0;
        long long cur = page_id;
        while (cur != 0 && depth < 22) {
            const mkt_category *cat = find_category(state, cur);
            if (!cat) break;
            chain[depth++] = cur;
            cur = cat->parent_id;
        }
        for (int i = depth - 1; i >= 0 && crumb_count < 24; i--) {
            const mkt_category *cat = find_category(state, chain[i]);
            crumbs[crumb_count] = cat ? cat->rel_path : "";
            crumb_ids[crumb_count++] = chain[i];
        }
    }

    cui_row(ui, .gap = 12, .align = CUI_ALIGN_CENTER, .wrap = true, .width = CUI_FILL) {
        if (cui_button(ui, mkt_tr(from_categories ? MKT_S_CATEGORY_BACK_CATEGORIES
                                                   : MKT_S_CATEGORY_BACK),
                       .icon = CUI_ICON_ARROW_LEFT,
                       .variant = CUI_BUTTON_OUTLINE, .size = CUI_SIZE_SM)) {
            nav_action = 1;
        }
        int clicked = cui_breadcrumb(ui, crumbs, crumb_count);
        if (clicked >= 0 && clicked < crumb_count) {
            if (crumb_ids[clicked] < 0) nav_action = 1;
            else {
                nav_action = 2;
                nav_id = crumb_ids[clicked];
            }
        }
    }
    if (nav_action == 1) {
        mkt_shell_close_category_page(state);
        cui_scroll_to(ui, scroll_id, 0.0f);
        return;
    }
    if (nav_action == 2 && nav_id != page_id) {
        mkt_shell_open_category_page(state, nav_id);
        cui_scroll_to(ui, scroll_id, 0.0f);
        return;
    }


    if (page_id != 0 && category_has_children(state, page_id)) {
        char toggle_label[160];
        snprintf(toggle_label, sizeof toggle_label, "%s %s",
                 state->category_subcats_open ? "\xe2\x96\xbc" : "\xe2\x96\xb6",
                 mkt_tr(MKT_S_CATEGORY_SUBCATEGORIES));
        if (cui_button(ui, toggle_label, .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM)) {
            state->category_subcats_open = !state->category_subcats_open;
        }
        if (state->category_subcats_open) {
            category_tile_action sub_action;
            memset(&sub_action, 0, sizeof sub_action);
            cui_box(ui, .dir = CUI_GRID, .columns = 4, .min_column_width = 200, .gap = 12,
                    .width = CUI_FILL) {
                for (size_t i = 0; i < state->cats.count; i++) {
                    const mkt_category *cat = &state->cats.items[i];
                    if (cat->parent_id != page_id) continue;
                    category_tile(ui, state, cat->id, cat->name, "",
                                  category_book_count(state, cat->id), &sub_action);
                }
            }
            if (sub_action.kind == MKT_CATEGORY_ACTION_OPEN) {
                state->selected_id = sub_action.id;
                mkt_shell_open_category_page(state, sub_action.id);
                cui_scroll_to(ui, scroll_id, 0.0f);
                return;
            }
            run_category_card_action(state, &sub_action);
        }
    }
    category_search_bar(ui, state);
    cui_row(ui, .width = CUI_FILL, .justify = CUI_JUSTIFY_BETWEEN) {
        {
            static const char *group_labels[] = { "None", "By category", "By collection" };
            int g = state->category_group_by;
            if (cui_segmented(ui, "category-group-by", group_labels, 3, &g)) {
                (void)mkt_shell_set_category_group_by(state, g);
            }
        }
        {
            static const char *view_labels[] = { "List", "Grid" };
            int v = state->category_books_grid ? 1 : 0;
            if (cui_segmented(ui, "category-view", view_labels, 2, &v)) {
                state->category_books_grid = (v == 1);
            }
        }
    }
    bool searching = text_has_tokens(state->category_search_text);
    char count[96];
    if (searching) {
        snprintf(count, sizeof count, mkt_tr(MKT_S_SEARCH_RESULTS_FMT),
                 (int)state->category_books.count, (int)state->category_page_total);
    } else {
        snprintf(count, sizeof count, mkt_tr(MKT_S_CATEGORY_COUNT_FMT),
                 (int)state->category_books.count);
    }
    cui_secondary(ui, count);

    if (state->category_books.count == 0) {
        if (searching && state->category_page_total > 0) {
            state->browser_state = MKT_LIBRARY_BROWSER_NO_RESULTS;
            if (cui_empty_state(ui, mkt_tr(MKT_S_SEARCH_NO_RESULTS_TITLE),
                                .icon = CUI_ICON_SEARCH,
                                .description = mkt_tr(MKT_S_CATEGORY_SEARCH_NO_RESULTS_DESC),
                                .action = mkt_tr(MKT_S_CATEGORY_SEARCH_CLEAR))) {
                (void)mkt_shell_set_category_search_text(state, "");
                library_reset_scrolls(ui);
            }
            return;
        }
        state->browser_state = MKT_LIBRARY_BROWSER_EMPTY;
        cui_empty_state(ui, mkt_tr(MKT_S_CATEGORY_EMPTY), .icon = CUI_ICON_INBOX);
        return;
    }
    state->browser_state = MKT_LIBRARY_BROWSER_BOOKS;
    if (state->category_group_by == 1) {
        /* Group books by their direct category. */
        long long groups[256];
        int group_count = 0;
        for (size_t i = 0; i < state->category_books.count; i++) {
            const mkt_book_list_item *b = ordered_book_in(&state->category_books,
                                                          state->category_book_order, i, NULL);
            if (!b) continue;
            bool found = false;
            for (int g = 0; g < group_count; g++) {
                if (groups[g] == b->category_id) { found = true; break; }
            }
            if (!found && group_count < 256) groups[group_count++] = b->category_id;
        }
        for (int g = 0; g < group_count; g++) {
            const mkt_category *cat = find_category(state, groups[g]);
            const char *name = cat ? cat->name : mkt_tr(MKT_S_CATEGORIES_UNCATEGORIZED);
            cui_text(ui, name, .font = CUI_FONT_MEDIUM, .size = 14.0f);
            /* Build a temp list of books in this group. */
            mkt_book_list tmp;
            memset(&tmp, 0, sizeof tmp);
            for (size_t i = 0; i < state->category_books.count; i++) {
                const mkt_book_list_item *book = ordered_book_in(&state->category_books,
                                                                state->category_book_order, i, NULL);
                if (!book || book->category_id != groups[g]) continue;
                if (tmp.count == tmp.cap) {
                    size_t cap = tmp.cap ? tmp.cap * 2 : 16;
                    mkt_book_list_item *next = realloc(tmp.items, cap * sizeof *next);
                    if (!next) break;
                    tmp.items = next;
                    tmp.cap = cap;
                }
                tmp.items[tmp.count++] = *book;
            }
            size_t *order = NULL;
            if (tmp.count > 0) {
                order = malloc(tmp.count * sizeof *order);
                if (order) for (size_t i = 0; i < tmp.count; i++) order[i] = i;
            }
            if (state->category_books_grid) {
                render_book_grid(ui, state, &tmp, order);
            } else {
                int group_h = (int)((float)tmp.count * MKT_BOOK_ROW_COMPACT_HEIGHT);
                if (group_h > (int)browser_height(ui)) group_h = (int)browser_height(ui);
                library_book_list(ui, state, &tmp, order, false, group_h);
            }
            free(order);
            mkt_book_list_free(&tmp);
        }
    } else if (state->category_group_by == 2) {
        if (state->db) {
            mkt_collection_list_free(&state->collections);
            (void)mkt_repo_collections_list(state->db, &state->collections);
        }
        bool *has_collection = calloc(state->category_books.count, sizeof *has_collection);
        for (size_t c = 0; c < state->collections.count; c++) {
            mkt_collection *coll = &state->collections.items[c];
            long long *ids = NULL;
            size_t id_count = 0;
            if (mkt_repo_collections_book_ids(state->db, coll->id, &ids, &id_count) != MKT_OK) {
                free(ids);
                continue;
            }
            mkt_book_list tmp;
            memset(&tmp, 0, sizeof tmp);
            for (size_t i = 0; i < state->category_books.count; i++) {
                const mkt_book_list_item *book = ordered_book_in(&state->category_books,
                                                                state->category_book_order, i, NULL);
                if (!book) continue;
                bool assigned = false;
                for (size_t k = 0; k < id_count; k++) {
                    if (ids[k] == book->id) { assigned = true; break; }
                }
                if (!assigned) continue;
                if (has_collection) has_collection[i] = true;
                if (tmp.count == tmp.cap) {
                    size_t cap = tmp.cap ? tmp.cap * 2 : 16;
                    mkt_book_list_item *next = realloc(tmp.items, cap * sizeof *next);
                    if (!next) break;
                    tmp.items = next;
                    tmp.cap = cap;
                }
                tmp.items[tmp.count++] = *book;
            }
            free(ids);
            if (tmp.count == 0) {
                mkt_book_list_free(&tmp);
                continue;
            }
            cui_text(ui, coll->name, .font = CUI_FONT_MEDIUM, .size = 14.0f);
            size_t *order = malloc(tmp.count * sizeof *order);
            if (order) for (size_t i = 0; i < tmp.count; i++) order[i] = i;
            if (state->category_books_grid) {
                render_book_grid(ui, state, &tmp, order);
            } else {
                int group_h = (int)((float)tmp.count * MKT_BOOK_ROW_COMPACT_HEIGHT);
                if (group_h > (int)browser_height(ui)) group_h = (int)browser_height(ui);
                library_book_list(ui, state, &tmp, order, false, group_h);
            }
            free(order);
            mkt_book_list_free(&tmp);
        }
        mkt_book_list tmp;
        memset(&tmp, 0, sizeof tmp);
        for (size_t i = 0; i < state->category_books.count; i++) {
            const mkt_book_list_item *book = ordered_book_in(&state->category_books,
                                                            state->category_book_order, i, NULL);
            if (!book) continue;
            if (has_collection && has_collection[i]) continue;
            if (tmp.count == tmp.cap) {
                size_t cap = tmp.cap ? tmp.cap * 2 : 16;
                mkt_book_list_item *next = realloc(tmp.items, cap * sizeof *next);
                if (!next) break;
                tmp.items = next;
                tmp.cap = cap;
            }
            tmp.items[tmp.count++] = *book;
        }
        free(has_collection);
        if (tmp.count > 0) {
            cui_text(ui, "No collection", .font = CUI_FONT_MEDIUM, .size = 14.0f);
            size_t *order = malloc(tmp.count * sizeof *order);
            if (order) for (size_t i = 0; i < tmp.count; i++) order[i] = i;
            if (state->category_books_grid) {
                render_book_grid(ui, state, &tmp, order);
            } else {
                int group_h = (int)((float)tmp.count * MKT_BOOK_ROW_COMPACT_HEIGHT);
                if (group_h > (int)browser_height(ui)) group_h = (int)browser_height(ui);
                library_book_list(ui, state, &tmp, order, false, group_h);
            }
            free(order);
        }
        mkt_book_list_free(&tmp);

    } else {
        if (state->category_books_grid) {
            render_book_grid(ui, state, &state->category_books, state->category_book_order);
        } else {
            library_book_list(ui, state, &state->category_books, state->category_book_order, false, 0);
        }
    }
}

static void tag_page_load_books(mkt_shell_state *state) {
    mkt_book_list_free(&state->tag_books);
    free(state->tag_book_order);
    state->tag_book_order = NULL;
    state->tag_page_total = 0;
    if (!state->db || state->selected_tag_id == 0) return;
    mkt_book_query q;
    mkt_book_query_clear(&q);
    q.tag_id = state->selected_tag_id;
    mkt_search_info info;
    if (mkt_repo_search_books(state->db, &q, &state->tag_books, &info) == MKT_OK) {
        state->tag_page_total = state->tag_books.count;
    }
}

static void missing_page_load(mkt_shell_state *state);
static void duplicates_page_load(mkt_shell_state *state);
static void duplicates_page(cui_ctx *ui, mkt_shell_state *state);
static void tags_page(cui_ctx *ui, mkt_shell_state *state) {
    if (!state->has_root || !state->root_valid || !state->db) {
        cui_card(ui, .gap = 10, .max_width = 560) {
            cui_label(ui, mkt_tr(MKT_S_CATEGORIES_NO_ROOT));
        }
        return;
    }

    if (state->selected_tag_id != 0) {
        mkt_tag *t = NULL;
        for (size_t i = 0; i < state->tags.count; i++) {
            if (state->tags.items[i].id == state->selected_tag_id) { t = &state->tags.items[i]; break; }
        }
        if (cui_button(ui, mkt_tr(MKT_S_TAGS_BACK), .icon = CUI_ICON_ARROW_LEFT,
                       .variant = CUI_BUTTON_OUTLINE, .size = CUI_SIZE_SM)) {
            state->selected_tag_id = 0;
            mkt_book_list_free(&state->tag_books);
            free(state->tag_book_order);
            state->tag_book_order = NULL;
        }
        if (t) cui_heading(ui, t->name, 3);
        char count[64];
        snprintf(count, sizeof count, mkt_tr(MKT_S_TAGS_COUNT_FMT), (int)state->tag_books.count);
        cui_secondary(ui, count);
        if (state->tag_books.count == 0) {
            cui_empty_state(ui, mkt_tr(MKT_S_LIBRARY_EMPTY_TITLE), .icon = CUI_ICON_TAG);
        } else {
            library_book_list(ui, state, &state->tag_books, state->tag_book_order, false, 0);
        }
        return;
    }

    cui_row(ui, .gap = 8, .align = CUI_ALIGN_END, .width = CUI_FILL) {
        cui_spacer(ui);
        if (cui_button(ui, mkt_tr(MKT_S_TAGS_NEW), .icon = CUI_ICON_PLUS,
                       .variant = CUI_BUTTON_PRIMARY, .size = CUI_SIZE_SM)) {
            state->dialog_input[0] = '\0';
            state->dialog_error[0] = '\0';
            state->tag_name_cursor = 0;
            state->tag_name_anchor = 0;
            state->tag_name_field_dirty = false;
            state->tag_name_field_submit = false;
            state->dialog = MKT_DIALOG_NEW_TAG;
        }
    }

    if (state->tags.count == 0) {
        cui_empty_state(ui, mkt_tr(MKT_S_TAGS_EMPTY), .icon = CUI_ICON_TAG);
        return;
    }

    for (size_t i = 0; i < state->tags.count; i++) {
        mkt_tag *t = &state->tags.items[i];
        long long *ids = NULL;
        size_t cnt = 0;
        (void)mkt_repo_tags_book_ids(state->db, t->id, &ids, &cnt);
        free(ids);
        bool card_clicked = false;
        cui_card_opts card_opts = { .gap = 6, .hoverable = true };
        if (cui_card_begin(ui, &card_opts)) card_clicked = true;
        {
            cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER, .width = CUI_FILL) {
                cui_icon(ui, CUI_ICON_TAG, 18.0f, CUI_COLOR_ACCENT);
                cui_text(ui, t->name, .font = CUI_FONT_MEDIUM, .width = CUI_FILL);
                char cbuf[64];
                snprintf(cbuf, sizeof cbuf, mkt_tr(MKT_S_TAGS_COUNT_FMT), (int)cnt);
                cui_secondary(ui, cbuf);
            }
            cui_row(ui, .gap = 8) {
                if (cui_button(ui, mkt_tr(MKT_S_CATEGORIES_RENAME), .size = CUI_SIZE_SM,
                               .variant = CUI_BUTTON_GHOST)) {
                    state->tag_dialog_id = t->id;
                    snprintf(state->dialog_input, sizeof state->dialog_input, "%s", t->name);
                    state->dialog_error[0] = '\0';
                    size_t ln = strlen(state->dialog_input);
                    state->tag_name_cursor = ln;
                    state->tag_name_anchor = ln;
                    state->tag_name_field_dirty = false;
                    state->tag_name_field_submit = false;
                    state->dialog = MKT_DIALOG_RENAME_TAG;
                }
                if (cui_button(ui, mkt_tr(MKT_S_DELETE), .size = CUI_SIZE_SM,
                               .variant = CUI_BUTTON_DANGER)) {
                    state->tag_dialog_id = t->id;
                    state->dialog_error[0] = '\0';
                    state->dialog = MKT_DIALOG_DELETE_TAG;
                }
            }
        }
        cui_card_end(ui);
        if (card_clicked) {
            double now = cui_time(ui);
            if (state->last_clicked_tag_id == t->id &&
                (now - state->last_tag_click_time) <= 0.4) {
                state->selected_tag_id = t->id;
                tag_page_load_books(state);
                state->last_clicked_tag_id = 0;
            } else {
                state->last_clicked_tag_id = t->id;
                state->last_tag_click_time = now;
            }
        }
    }
}

static void missing_page_load(mkt_shell_state *state) {
    mkt_book_list_free(&state->missing_books_list);
    free(state->missing_selected);
    state->missing_selected = NULL;
    state->missing_selected_count = 0;
    state->missing_selected_cap = 0;
    mkt_book_list_free(&state->duplicate_books_list);
    free(state->duplicate_sizes);
    free(state->duplicate_hashes);
    state->duplicate_sizes = NULL;
    state->duplicate_hashes = NULL;
    state->duplicate_hash_count = 0;
    state->duplicates_dirty = true;
    if (!state->db) return;
    mkt_book_list all;
    memset(&all, 0, sizeof all);
    if (mkt_repo_books_list_all(state->db, &all) != MKT_OK) { mkt_book_list_free(&all); return; }
    for (size_t i = 0; i < all.count; i++) {
        if (!all.items[i].missing) continue;
        if (state->missing_books_list.count == state->missing_books_list.cap) {
            size_t newcap = state->missing_books_list.cap ? state->missing_books_list.cap * 2 : 16;
            mkt_book_list_item *p = realloc(state->missing_books_list.items, newcap * sizeof *p);
            if (!p) break;
            state->missing_books_list.items = p;
            state->missing_books_list.cap = newcap;
        }
        state->missing_books_list.items[state->missing_books_list.count++] = all.items[i];
    }
    mkt_book_list_free(&all);
    if (state->missing_books_list.count > 0) {
        state->missing_selected = calloc(state->missing_books_list.count, sizeof(bool));
        state->missing_selected_cap = state->missing_books_list.count;
    }
}

static void missing_page(cui_ctx *ui, mkt_shell_state *state) {
    if (!state->has_root || !state->root_valid || !state->db) {
        cui_card(ui, .gap = 10, .max_width = 560) {
            cui_label(ui, mkt_tr(MKT_S_CATEGORIES_NO_ROOT));
        }
        return;
    }
    if (state->missing_books_list.count == 0 && state->missing_selected == NULL &&
        state->missing_selected_cap == 0) {
        missing_page_load(state);
    }

    cui_row(ui, .gap = 8, .align = CUI_ALIGN_END, .width = CUI_FILL) {
        cui_spacer(ui);
        if (cui_button(ui, "Select all", .size = CUI_SIZE_SM, .variant = CUI_BUTTON_GHOST)) {
            for (size_t i = 0; i < state->missing_books_list.count; i++) {
                if (state->missing_selected && !state->missing_selected[i]) {
                    state->missing_selected[i] = true;
                    state->missing_selected_count++;
                }
            }
        }
        if (cui_button(ui, "Clear", .size = CUI_SIZE_SM, .variant = CUI_BUTTON_GHOST)) {
            if (state->missing_selected) {
                for (size_t i = 0; i < state->missing_books_list.count; i++) state->missing_selected[i] = false;
            }
            state->missing_selected_count = 0;
        }
        if (cui_button(ui, "Remove selected", .size = CUI_SIZE_SM, .variant = CUI_BUTTON_DANGER)) {
            if (state->missing_selected) {
                for (size_t i = 0; i < state->missing_books_list.count; i++) {
                    if (state->missing_selected[i]) {
                        (void)mkt_repo_books_hide(state->db, state->missing_books_list.items[i].id);
                    }
                }
            }
            missing_page_load(state);
            mkt_shell_refresh_library(state);
            set_message(state, false, "Removed selected missing files from the library.");
        }
        if (cui_button(ui, "Relink selected", .size = CUI_SIZE_SM, .variant = CUI_BUTTON_PRIMARY)) {
            int relinked = 0;
            if (state->missing_selected) {
                for (size_t i = 0; i < state->missing_books_list.count; i++) {
                    if (!state->missing_selected[i]) continue;
                    char path[1024] = {0};
                    if (!cui_app_file_dialog(NULL,
                            &(cui_file_dialog_opts){ .kind = CUI_FILE_OPEN,
                                .title = "Choose replacement file" },
                            path, sizeof path) || !path[0]) continue;
                    size_t rootlen = strlen(state->root);
                    if (strncmp(path, state->root, rootlen) != 0) {
                        set_message(state, true, "Selected file is outside the library root.");
                        continue;
                    }
                    char rel[1024];
                    snprintf(rel, sizeof rel, "%s", path + rootlen);
                    /* strip leading separator */
                    size_t pos = 0;
                    while (rel[pos] == '/' || rel[pos] == '\\') pos++;
                    if (pos > 0) memmove(rel, rel + pos, strlen(rel + pos) + 1);
                    /* normalize separators to forward slashes */
                    for (char *p = rel; *p; p++) if (*p == '\\') *p = '/';
                    if (mkt_repo_books_relink(state->db, state->missing_books_list.items[i].id, rel) == MKT_OK) {
                        relinked++;
                    }
                }
            }
            missing_page_load(state);
            mkt_shell_refresh_library(state);
            char msg[128];
            snprintf(msg, sizeof msg, "Relinked %d missing file(s).", relinked);
            set_message(state, false, msg);
        }
        if (cui_button(ui, "Preserve all", .size = CUI_SIZE_SM, .variant = CUI_BUTTON_OUTLINE)) {
            set_message(state, false, "Kept missing file records.");
        }
    }

    if (state->missing_books_list.count == 0) {
        cui_empty_state(ui, "No missing files", .icon = CUI_ICON_CHECK);
        return;
    }

    static cui_grid_column cols[4] = {
        { .title = "Title", .width = 220, .sortable = true },
        { .title = "Path", .width = 320, .sortable = true },
        { .title = "Format", .width = 80, .sortable = true },
        { .title = "Author", .width = 160, .sortable = true }
    };
    int first = 0, last = 0;
    if (cui_data_grid_begin(ui, "missing-grid", cols, 4,
                            (int)state->missing_books_list.count, &first, &last,
                            .height = CUI_PX(420),
                            .selected = state->missing_selected)) {
        for (int r = first; r < last; r++) {
            if (r < 0 || (size_t)r >= state->missing_books_list.count) continue;
            mkt_book_list_item *b = &state->missing_books_list.items[r];
            cui_data_grid_row(ui, r);
            const char *title = b->title[0] ? b->title : b->filename;
            cui_data_grid_cell_text(ui, title);
            cui_data_grid_cell_text(ui, b->rel_path);
            cui_data_grid_cell_text(ui, b->format);
            cui_data_grid_cell_text(ui, b->author[0] ? b->author : "");
        }
        cui_data_grid_end(ui);
    }
}
static void duplicates_page_load(mkt_shell_state *state) {
    mkt_book_list_free(&state->duplicate_books_list);
    free(state->duplicate_sizes);
    free(state->duplicate_hashes);
    state->duplicate_sizes = NULL;
    state->duplicate_hashes = NULL;
    state->duplicate_hash_count = 0;
    if (!state->db) return;
    if (mkt_repo_books_list_duplicates(state->db, &state->duplicate_books_list) != MKT_OK) return;
    /* Populate sidecar sizes/hashes from content_hash string (hash-size). */
    state->duplicate_sizes = calloc(state->duplicate_books_list.count ? state->duplicate_books_list.count : 1,
                                    sizeof *state->duplicate_sizes);
    state->duplicate_hashes = calloc(state->duplicate_books_list.count ? state->duplicate_books_list.count : 1,
                                     sizeof *state->duplicate_hashes);
    for (size_t i = 0; i < state->duplicate_books_list.count; i++) {
        unsigned long long h = 0, sz = 0;
        (void)sscanf(state->duplicate_books_list.items[i].content_hash, "%16llx-%llu", &h, &sz);
        state->duplicate_sizes[i] = sz;
        state->duplicate_hashes[i] = h;
    }
    state->duplicate_hash_count = state->duplicate_books_list.count;
}

static void duplicates_page(cui_ctx *ui, mkt_shell_state *state) {
    if (!state->has_root || !state->root_valid || !state->db) {
        cui_card(ui, .gap = 10, .max_width = 560) {
            cui_label(ui, mkt_tr(MKT_S_CATEGORIES_NO_ROOT));
        }
        return;
    }
    if (state->duplicates_dirty) {
        mkt_book_list_free(&state->duplicate_books_list);
        free(state->duplicate_sizes);
        free(state->duplicate_hashes);
        state->duplicate_sizes = NULL;
        state->duplicate_hashes = NULL;
        state->duplicate_hash_count = 0;
    state->duplicates_dirty = true;
        state->duplicates_dirty = false;
        duplicates_page_load(state);
    }
    if (state->duplicate_books_list.count == 0) {
        cui_card(ui, .gap = 10, .max_width = 560) {
            cui_secondary(ui, mkt_tr(MKT_S_DUPLICATES_NONE));
        }
        return;
    }
    /* Group consecutive duplicates by title (+author) with a header. */
    size_t i = 0;
    while (i < state->duplicate_books_list.count) {
        size_t group_start = i;
        size_t group_count = 0;
        while (i < state->duplicate_books_list.count &&
               state->duplicate_sizes[i] == state->duplicate_sizes[group_start] &&
               state->duplicate_hashes[i] == state->duplicate_hashes[group_start]) {
            group_count++;
            i++;
        }
        char header[300];
        snprintf(header, sizeof header, "Duplicate content (%zu files, %llu bytes)",
                 group_count, (unsigned long long)state->duplicate_sizes[group_start]);
        cui_card(ui, .gap = 6, .width = CUI_FILL) {
            cui_text(ui, header);
            for (size_t k = group_start; k < group_start + group_count; k++) {
                const mkt_book_list_item *b = &state->duplicate_books_list.items[k];
                cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER, .width = CUI_FILL) {
                    cui_column(ui, .gap = 2, .width = CUI_GROW(1)) {
                        if (b->missing) {
                            cui_text(ui, b->filename, .color = CUI_COLOR_WARNING);
                        } else {
                            cui_text(ui, b->filename);
                        }
                        cui_secondary(ui, b->rel_path);
                    }
                    char open_label[128];
                    snprintf(open_label, sizeof open_label, "%s##%zu", mkt_tr(MKT_S_OPEN_DOCUMENT), k);
                    if (cui_button(ui, open_label, .size = CUI_SIZE_SM)) {
                        char full[2200];
                        if (!book_full_path(state, b->rel_path, full, sizeof full) ||
                            !mkt_platform_open_path(full)) {
                            char line[400];
                            snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_OPEN_FAILED_FMT), b->filename);
                            set_message(state, true, line);
                        }
                    }
                }
            }
        }
    }
}


static void collection_page_load_books(mkt_shell_state *state) {
    mkt_book_list_free(&state->collection_books);
    free(state->collection_book_order);
    state->collection_book_order = NULL;
    state->collection_page_total = 0;
    if (!state->db || state->selected_collection_id == 0) return;
    mkt_book_query q;
    mkt_book_query_clear(&q);
    q.collection_id = state->selected_collection_id;
    mkt_search_info info;
    if (mkt_repo_search_books(state->db, &q, &state->collection_books, &info) == MKT_OK) {
        state->collection_page_total = state->collection_books.count;
    }
}

static void collections_page(cui_ctx *ui, mkt_shell_state *state) {
    if (!state->has_root || !state->root_valid || !state->db) {
        cui_card(ui, .gap = 10, .max_width = 560) {
            cui_label(ui, mkt_tr(MKT_S_CATEGORIES_NO_ROOT));
        }
        return;
    }

    if (state->selected_collection_id != 0) {
        mkt_collection *c = NULL;
        for (size_t i = 0; i < state->collections.count; i++) {
            if (state->collections.items[i].id == state->selected_collection_id) { c = &state->collections.items[i]; break; }
        }
        if (cui_button(ui, mkt_tr(MKT_S_TAGS_BACK), .icon = CUI_ICON_ARROW_LEFT,
                       .variant = CUI_BUTTON_OUTLINE, .size = CUI_SIZE_SM)) {
            state->selected_collection_id = 0;
            mkt_book_list_free(&state->collection_books);
            free(state->collection_book_order);
            state->collection_book_order = NULL;
        }
        if (c) cui_heading(ui, c->name, 3);
        char count[64];
        snprintf(count, sizeof count, mkt_tr(MKT_S_COLLECTIONS_COUNT_FMT), (int)state->collection_books.count);
        cui_secondary(ui, count);
        if (state->collection_books.count == 0) {
            cui_empty_state(ui, mkt_tr(MKT_S_LIBRARY_EMPTY_TITLE), .icon = CUI_ICON_BOOKMARK);
        } else {
            library_book_list(ui, state, &state->collection_books, state->collection_book_order, false, 0);
        }
        return;
    }

    cui_row(ui, .gap = 8, .align = CUI_ALIGN_END, .width = CUI_FILL) {
        cui_spacer(ui);
        if (cui_button(ui, mkt_tr(MKT_S_COLLECTIONS_NEW), .icon = CUI_ICON_PLUS,
                       .variant = CUI_BUTTON_PRIMARY, .size = CUI_SIZE_SM)) {
            state->collection_dialog_input[0] = '\0';
            state->dialog_error[0] = '\0';
            state->collection_name_cursor = 0;
            state->collection_name_anchor = 0;
            state->collection_name_field_dirty = false;
            state->collection_name_field_submit = false;
            state->dialog = MKT_DIALOG_NEW_COLLECTION;
        }
    }

    if (state->collections.count == 0) {
        cui_empty_state(ui, mkt_tr(MKT_S_COLLECTIONS_EMPTY), .icon = CUI_ICON_BOOKMARK);
        return;
    }

    for (size_t i = 0; i < state->collections.count; i++) {
        mkt_collection *c = &state->collections.items[i];
        long long *ids = NULL;
        size_t cnt = 0;
        (void)mkt_repo_collections_book_ids(state->db, c->id, &ids, &cnt);
        free(ids);
        bool card_clicked = false;
        cui_card_opts card_opts = { .gap = 6, .hoverable = true };
        if (cui_card_begin(ui, &card_opts)) card_clicked = true;
        {
            cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER, .width = CUI_FILL) {
                cui_icon(ui, CUI_ICON_BOOKMARK, 18.0f, CUI_COLOR_ACCENT);
                cui_text(ui, c->name, .font = CUI_FONT_MEDIUM, .width = CUI_FILL);
                char cbuf[64];
                snprintf(cbuf, sizeof cbuf, mkt_tr(MKT_S_COLLECTIONS_COUNT_FMT), (int)cnt);
                cui_secondary(ui, cbuf);
            }
            cui_row(ui, .gap = 8) {
                if (cui_button(ui, mkt_tr(MKT_S_CATEGORIES_RENAME), .size = CUI_SIZE_SM,
                               .variant = CUI_BUTTON_GHOST)) {
                    state->collection_dialog_id = c->id;
                    snprintf(state->collection_dialog_input, sizeof state->collection_dialog_input, "%s", c->name);
                    state->dialog_error[0] = '\0';
                    size_t ln = strlen(state->collection_dialog_input);
                    state->collection_name_cursor = ln;
                    state->collection_name_anchor = ln;
                    state->collection_name_field_dirty = false;
                    state->collection_name_field_submit = false;
                    state->dialog = MKT_DIALOG_RENAME_COLLECTION;
                }
                if (cui_button(ui, mkt_tr(MKT_S_DELETE), .size = CUI_SIZE_SM,
                               .variant = CUI_BUTTON_DANGER)) {
                    state->collection_dialog_id = c->id;
                    state->dialog_error[0] = '\0';
                    state->dialog = MKT_DIALOG_DELETE_COLLECTION;
                }
            }
        }
        cui_card_end(ui);
        if (card_clicked) {
            state->selected_collection_id = c->id;
            collection_page_load_books(state);
        }
    }
}

static void reading_list_page_load_books(mkt_shell_state *state) {
    mkt_book_list_free(&state->reading_list_books);
    free(state->reading_list_book_order);
    state->reading_list_book_order = NULL;
    state->reading_list_page_total = 0;
    if (!state->db || state->selected_reading_list_id == 0) return;
    long long *ids = NULL;
    size_t cnt = 0;
    if (mkt_repo_reading_lists_book_ids(state->db, state->selected_reading_list_id, &ids, &cnt) != MKT_OK) return;
    for (size_t i = 0; i < cnt; i++) {
        mkt_book_details details;
        memset(&details, 0, sizeof details);
        if (mkt_repo_books_get_details(state->db, ids[i], &details) != MKT_OK) continue;
        if (state->reading_list_books.count == state->reading_list_books.cap) {
            size_t next = state->reading_list_books.cap ? state->reading_list_books.cap * 2 : 16;
            mkt_book_list_item *items = realloc(state->reading_list_books.items, next * sizeof *items);
            if (!items) { mkt_book_details_free(&details); break; }
            state->reading_list_books.items = items;
            state->reading_list_books.cap = next;
        }
        mkt_book_list_item *it = &state->reading_list_books.items[state->reading_list_books.count++];
        memset(it, 0, sizeof *it);
        it->id = details.id;
        it->category_id = details.category_id;
        snprintf(it->filename, sizeof it->filename, "%s", details.filename);
        snprintf(it->rel_path, sizeof it->rel_path, "%s", details.rel_path);
        snprintf(it->format, sizeof it->format, "%s", details.format);
        it->missing = details.missing;
        snprintf(it->title, sizeof it->title, "%s", details.title);
        if (details.author_count > 0 && details.authors && details.authors[0])
            snprintf(it->author, sizeof it->author, "%s", details.authors[0]);
        snprintf(it->publisher, sizeof it->publisher, "%s", details.publisher);
        it->pub_year = details.pub_year;
        snprintf(it->cover_path, sizeof it->cover_path, "%s", details.cover_path);
        snprintf(it->cover_kind, sizeof it->cover_kind, "%s", details.cover_kind);
        snprintf(it->added_at, sizeof it->added_at, "%s", details.added_at);
        mkt_book_details_free(&details);
    }
    free(ids);
    state->reading_list_page_total = state->reading_list_books.count;
}

static void reading_lists_page(cui_ctx *ui, mkt_shell_state *state) {
    if (!state->has_root || !state->root_valid || !state->db) {
        cui_card(ui, .gap = 10, .max_width = 560) {
            cui_label(ui, mkt_tr(MKT_S_CATEGORIES_NO_ROOT));
        }
        return;
    }

    if (state->selected_reading_list_id != 0) {
        mkt_reading_list *rl = NULL;
        for (size_t i = 0; i < state->reading_lists.count; i++) {
            if (state->reading_lists.items[i].id == state->selected_reading_list_id) { rl = &state->reading_lists.items[i]; break; }
        }
        if (cui_button(ui, mkt_tr(MKT_S_READING_LISTS_BACK), .icon = CUI_ICON_ARROW_LEFT,
                       .variant = CUI_BUTTON_OUTLINE, .size = CUI_SIZE_SM)) {
            state->selected_reading_list_id = 0;
            mkt_book_list_free(&state->reading_list_books);
            free(state->reading_list_book_order);
            state->reading_list_book_order = NULL;
        }
        if (rl) cui_heading(ui, rl->name, 3);
        char count[64];
        snprintf(count, sizeof count, mkt_tr(MKT_S_READING_LISTS_COUNT_FMT), (int)state->reading_list_books.count);
        cui_secondary(ui, count);
        if (state->reading_list_books.count == 0) {
            cui_empty_state(ui, mkt_tr(MKT_S_LIBRARY_EMPTY_TITLE), .icon = CUI_ICON_LIST);
        } else {
            library_book_list(ui, state, &state->reading_list_books, state->reading_list_book_order, false, 0);
        }
        return;
    }

    cui_row(ui, .gap = 8, .align = CUI_ALIGN_END, .width = CUI_FILL) {
        cui_spacer(ui);
        if (cui_button(ui, mkt_tr(MKT_S_READING_LISTS_NEW), .icon = CUI_ICON_PLUS,
                       .variant = CUI_BUTTON_PRIMARY, .size = CUI_SIZE_SM)) {
            state->reading_list_dialog_input[0] = '\0';
            state->dialog_error[0] = '\0';
            state->reading_list_name_cursor = 0;
            state->reading_list_name_anchor = 0;
            state->reading_list_name_field_dirty = false;
            state->reading_list_name_field_submit = false;
            state->dialog = MKT_DIALOG_NEW_READING_LIST;
        }
    }

    if (state->reading_lists.count == 0) {
        cui_empty_state(ui, mkt_tr(MKT_S_READING_LISTS_EMPTY), .icon = CUI_ICON_LIST);
        return;
    }

    for (size_t i = 0; i < state->reading_lists.count; i++) {
        mkt_reading_list *rl = &state->reading_lists.items[i];
        long long *ids = NULL;
        size_t cnt = 0;
        (void)mkt_repo_reading_lists_book_ids(state->db, rl->id, &ids, &cnt);
        free(ids);
        bool card_clicked = false;
        cui_card_opts card_opts = { .gap = 6, .hoverable = true };
        if (cui_card_begin(ui, &card_opts)) card_clicked = true;
        {
            cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER, .width = CUI_FILL) {
                cui_icon(ui, CUI_ICON_LIST, 18.0f, CUI_COLOR_ACCENT);
                cui_text(ui, rl->name, .font = CUI_FONT_MEDIUM, .width = CUI_FILL);
                char cbuf[64];
                snprintf(cbuf, sizeof cbuf, mkt_tr(MKT_S_READING_LISTS_COUNT_FMT), (int)cnt);
                cui_secondary(ui, cbuf);
            }
            cui_row(ui, .gap = 8) {
                if (cui_button(ui, mkt_tr(MKT_S_CATEGORIES_RENAME), .size = CUI_SIZE_SM,
                               .variant = CUI_BUTTON_GHOST)) {
                    state->reading_list_dialog_id = rl->id;
                    snprintf(state->reading_list_dialog_input, sizeof state->reading_list_dialog_input, "%s", rl->name);
                    state->dialog_error[0] = '\0';
                    size_t ln = strlen(state->reading_list_dialog_input);
                    state->reading_list_name_cursor = ln;
                    state->reading_list_name_anchor = ln;
                    state->reading_list_name_field_dirty = false;
                    state->reading_list_name_field_submit = false;
                    state->dialog = MKT_DIALOG_RENAME_READING_LIST;
                }
                if (cui_button(ui, mkt_tr(MKT_S_DELETE), .size = CUI_SIZE_SM,
                               .variant = CUI_BUTTON_DANGER)) {
                    state->reading_list_dialog_id = rl->id;
                    state->dialog_error[0] = '\0';
                    state->dialog = MKT_DIALOG_DELETE_READING_LIST;
                }
            }
        }
        cui_card_end(ui);
        if (card_clicked) {
            state->selected_reading_list_id = rl->id;
            reading_list_page_load_books(state);
        }
    }
}

static void library_page(cui_ctx *ui, mkt_shell_state *state) {
    state->browser_state = MKT_LIBRARY_BROWSER_NONE;
    state->built_books = 0;
    state->built_categories = 0;
    if (!state->has_root) {
        cui_card(ui, .gap = 10, .max_width = 560) {
            cui_label(ui, mkt_tr(MKT_S_LIBRARY_NO_ROOT_TITLE));
            cui_secondary(ui, mkt_tr(MKT_S_LIBRARY_NO_ROOT_TEXT));
            if (cui_button(ui, mkt_tr(MKT_S_LIBRARY_CHOOSE), .icon = CUI_ICON_FOLDER_OPEN,
                           .variant = CUI_BUTTON_PRIMARY)) {
                choose_library_folder(state);
            }
        }
        return;
    }
    if (!state->root_valid) {
        cui_card(ui, .gap = 10, .max_width = 620) {
            cui_label(ui, mkt_tr(MKT_S_LIBRARY_INVALID_ROOT));
            cui_secondary(ui, state->root);
            if (cui_button(ui, mkt_tr(MKT_S_LIBRARY_CHOOSE), .icon = CUI_ICON_FOLDER_OPEN,
                           .variant = CUI_BUTTON_PRIMARY)) {
                choose_library_folder(state);
            }
        }
        return;
    }
    if (state->category_page_open) {
        if (state->message[0] != '\0') {
            if (state->message_error) cui_text(ui, state->message, .color = CUI_COLOR_DANGER);
            else cui_secondary(ui, state->message);
        }
        category_page(ui, state);
        return;
    }
    if (state->message[0] != '\0') {
        if (state->message_error) cui_text(ui, state->message, .color = CUI_COLOR_DANGER);
        else cui_secondary(ui, state->message);
    }
    dashboard_cards(ui, state);
    scan_card(ui, state);
    library_search_bar(ui, state);

    if (state->book_load_failed || state->search_failed) {
        state->browser_state = MKT_LIBRARY_BROWSER_ERROR;
        const char *title = state->search_failed ? mkt_tr(MKT_S_SEARCH_FAILED)
                                                 : mkt_tr(MKT_S_LIBRARY_ERROR_TITLE);
        if (cui_empty_state(ui, title,
                            .icon = CUI_ICON_CIRCLE_ALERT,
                            .description = mkt_tr(MKT_S_LIBRARY_ERROR_DESC),
                            .action = mkt_tr(MKT_S_LIBRARY_RETRY))) {
            if (state->search_failed && !state->book_load_failed) {
                (void)view_query_reload(state);
            } else {
                mkt_shell_refresh_library(state);
            }
        }
        return;
    }
    if (state->stats_total_books == 0 && state->scan_job) {
        state->browser_state = MKT_LIBRARY_BROWSER_LOADING;
        library_loading(ui);
        return;
    }
    if (state->stats_total_books == 0) {
        state->browser_state = MKT_LIBRARY_BROWSER_EMPTY;
        if (cui_empty_state(ui, mkt_tr(MKT_S_LIBRARY_EMPTY_TITLE),
                            .icon = CUI_ICON_INBOX,
                            .description = mkt_tr(MKT_S_LIBRARY_EMPTY_DESC),
                            .action = mkt_tr(MKT_S_SCAN_BUTTON))) {
            start_scan(state);
        }
        return;
    }
    /* Keep the Library page light for large libraries: until the user searches
     * or filters, render only the search section instead of the whole book
     * list. */
    if (!mkt_book_query_is_active(&state->query)) {
        state->browser_state = MKT_LIBRARY_BROWSER_IDLE;
        (void)cui_empty_state(ui, mkt_tr(MKT_S_SEARCH_LABEL),
                              .icon = CUI_ICON_SEARCH,
                              .description = mkt_tr(MKT_S_SEARCH_IDLE_DESC));
        return;
    }
    if (state->books.count == 0) {
        state->browser_state = MKT_LIBRARY_BROWSER_NO_RESULTS;
        if (cui_empty_state(ui, mkt_tr(MKT_S_SEARCH_NO_RESULTS_TITLE),
                            .icon = CUI_ICON_SEARCH,
                            .description = mkt_tr(MKT_S_SEARCH_NO_RESULTS_DESC),
                            .action = mkt_tr(MKT_S_FILTER_CLEAR_ALL))) {
            (void)mkt_shell_clear_library_query(state);
            library_reset_scrolls(ui);
        }
        return;
    }

    state->browser_state = MKT_LIBRARY_BROWSER_BOOKS;
    library_book_list(ui, state, &state->books, state->book_order, false, 0);
}

static void format_relative_date(const char *iso, char *out, size_t cap) {
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!iso || !iso[0]) return;
    int y = 0, m = 0, d = 0;
    if (sscanf(iso, "%d-%d-%d", &y, &m, &d) != 3) {
        snprintf(out, cap, "%s", iso);
        return;
    }
    time_t now = time(NULL);
    struct tm tm_now = *localtime(&now);
    tm_now.tm_hour = 0; tm_now.tm_min = 0; tm_now.tm_sec = 0;
    time_t today = mktime(&tm_now);
    struct tm tm_then;
    memset(&tm_then, 0, sizeof tm_then);
    tm_then.tm_year = y - 1900;
    tm_then.tm_mon = m - 1;
    tm_then.tm_mday = d;
    tm_then.tm_hour = 0; tm_then.tm_min = 0; tm_then.tm_sec = 0;
    time_t then = mktime(&tm_then);
    int days = (int)((today - then) / 86400);
    if (days <= 0) snprintf(out, cap, "Today");
    else if (days == 1) snprintf(out, cap, "Yesterday");
    else if (days < 30) snprintf(out, cap, "%d days ago", days);
    else snprintf(out, cap, "%s", iso);
}

static void render_reading_book(cui_ctx *ui, mkt_shell_state *state,
                                 const mkt_book_list_item *book) {
    mkt_reading_progress progress;
    memset(&progress, 0, sizeof progress);
    if (state->db) (void)mkt_repo_reading_progress_get(state->db, book->id, &progress);

    bool card_clicked = false;
    cui_card_opts card_opts = { .gap = 6, .hoverable = true };
    if (cui_card_begin(ui, &card_opts)) card_clicked = true;
    {
        cui_row(ui, .gap = 10, .align = CUI_ALIGN_CENTER, .width = CUI_FILL) {
            cui_texture cover = mkt_cover_cache_get(ui, &state->cover_cache, book->id, book->cover_path);
            if (cover) cui_image(ui, cover, .width = CUI_PX(48), .height = CUI_PX(72));
            else cui_icon(ui, CUI_ICON_FILE, 32.0f, CUI_COLOR_TEXT_MUTED);
            cui_column(ui, .gap = 2, .width = CUI_FILL) {
                cui_text(ui, book->title[0] ? book->title : book->filename,
                         .font = CUI_FONT_MEDIUM, .width = CUI_FILL);
                if (book->author[0]) cui_secondary(ui, book->author);
                float frac = 0.0f;
                if (progress.percent > 0) frac = (float)(progress.percent / 100.0);
                else if (progress.page > 0 && progress.total_pages > 0)
                    frac = (float)progress.page / (float)progress.total_pages;
                if (frac < 0) frac = 0;
                if (frac > 1) frac = 1;
                cui_progress(ui, frac, .height = 6, .show_value = true);
                char line[128];
                line[0] = '\0';
                if (progress.completed_at[0]) {
                    char rel[64];
                    format_relative_date(progress.completed_at, rel, sizeof rel);
                    snprintf(line, sizeof line, "Completed: %s", rel);
                } else if (progress.last_read_at[0]) {
                    char rel[64];
                    format_relative_date(progress.last_read_at, rel, sizeof rel);
                    snprintf(line, sizeof line, mkt_tr(MKT_S_LAST_READ_FMT), rel);
                }
                if (line[0]) cui_muted(ui, line);
            }
        }
    }
    cui_card_end(ui);
    book_context_menu(ui, state, book->id);
    if (card_clicked) {
        double now = cui_time(ui);
        if (state->last_clicked_book_id == book->id &&
            (now - state->last_click_time) <= 0.4) {
            open_book_from_view(state, book->id);
            state->last_clicked_book_id = 0;
        } else {
            state->last_clicked_book_id = book->id;
            state->last_click_time = now;
        }
    }
}

static bool contains_text_ci(const char *haystack, const char *needle);
static void currently_reading_page(cui_ctx *ui, mkt_shell_state *state) {
    if (!state->has_root || !state->root_valid || !state->db) {
        cui_card(ui, .gap = 10, .max_width = 560) {
            cui_label(ui, mkt_tr(MKT_S_CATEGORIES_NO_ROOT));
        }
        return;
    }

    /* Statistics card */
    {
        mkt_book_list rb;
        memset(&rb, 0, sizeof rb);
        mkt_book_query rq;
        mkt_book_query_clear(&rq);
        rq.reading_status = MKT_READING_STATUS_CURRENTLY_READING;
        mkt_search_info ri;
        memset(&ri, 0, sizeof ri);
        (void)mkt_repo_search_books(state->db, &rq, &rb, &ri);
        int pages_read = 0;
        double progress_sum = 0;
        int progress_n = 0;
        for (size_t i = 0; i < rb.count; i++) {
            mkt_reading_progress p;
            memset(&p, 0, sizeof p);
            if (mkt_repo_reading_progress_get(state->db, rb.items[i].id, &p) == MKT_OK && p.has_row) {
                pages_read += p.page;
                double frac = 0;
                bool have = false;
                if (p.percent > 0) { frac = p.percent; have = true; }
                else if (p.page > 0 && p.total_pages > 0) { frac = 100.0 * p.page / p.total_pages; have = true; }
                if (have) { progress_sum += frac; progress_n++; }
            }
        }
        int avg = progress_n > 0 ? (int)(progress_sum / progress_n) : 0;
        cui_row(ui, .gap = 12, .width = CUI_FILL) {
            cui_card(ui, .gap = 4, .width = CUI_FILL) {
                char buf[32];
                snprintf(buf, sizeof buf, "%d", (int)rb.count);
                cui_text(ui, buf, .font = CUI_FONT_DISPLAY, .size = 24);
                cui_secondary(ui, mkt_tr(MKT_S_CR_STAT_READING));
            }
            cui_card(ui, .gap = 4, .width = CUI_FILL) {
                char buf[32];
                snprintf(buf, sizeof buf, "%d", pages_read);
                cui_text(ui, buf, .font = CUI_FONT_DISPLAY, .size = 24);
                cui_secondary(ui, mkt_tr(MKT_S_CR_STAT_PAGES_READ));
            }
            cui_card(ui, .gap = 4, .width = CUI_FILL) {
                char buf[32];
                snprintf(buf, sizeof buf, "%d%%", avg);
                cui_text(ui, buf, .font = CUI_FONT_DISPLAY, .size = 24);
                cui_secondary(ui, mkt_tr(MKT_S_CR_STAT_AVG_PROGRESS));
            }
        }
        mkt_book_list_free(&rb);
    }

    cui_input(ui, "reading-search", state->entity_search, sizeof state->entity_search,
              .label = mkt_tr(MKT_S_CR_SEARCH_LABEL), .width = CUI_FILL);

    int statuses[] = { MKT_READING_STATUS_CURRENTLY_READING, MKT_READING_STATUS_PAUSED };
    const char *titles[] = { mkt_tr(MKT_S_CR_TAB_CURRENT), mkt_tr(MKT_S_CR_TAB_PAUSED) };
    for (int s = 0; s < 2; s++) {
        mkt_book_list books;
        memset(&books, 0, sizeof books);
        mkt_book_query q;
        mkt_book_query_clear(&q);
        q.reading_status = statuses[s];
        mkt_search_info info;
        memset(&info, 0, sizeof info);
        (void)mkt_repo_search_books(state->db, &q, &books, &info);
        if (books.count == 0) { mkt_book_list_free(&books); continue; }
        if (s == 1) {
            cui_heading(ui, titles[s], 3);
            char count[64];
            snprintf(count, sizeof count, mkt_tr(MKT_S_CR_COUNT_FMT), (int)books.count);
            cui_secondary(ui, count);
        }
        for (size_t i = 0; i < books.count; i++) {
            if (!contains_text_ci(books.items[i].title[0] ? books.items[i].title : books.items[i].filename,
                                 state->entity_search) &&
                !contains_text_ci(books.items[i].author, state->entity_search)) continue;
            render_reading_book(ui, state, &books.items[i]);
        }
        mkt_book_list_free(&books);
    }

    /* Completed books */
    mkt_book_list completed;
    memset(&completed, 0, sizeof completed);
    mkt_book_query qc;
    mkt_book_query_clear(&qc);
    qc.reading_status = MKT_READING_STATUS_COMPLETED;
    mkt_search_info infoc;
    memset(&infoc, 0, sizeof infoc);
    (void)mkt_repo_search_books(state->db, &qc, &completed, &infoc);
    if (completed.count > 0) {
        cui_heading(ui, mkt_tr(MKT_S_CR_COMPLETED), 3);
        char count[64];
        snprintf(count, sizeof count, mkt_tr(MKT_S_CR_COUNT_FMT), (int)completed.count);
        cui_secondary(ui, count);
        for (size_t i = 0; i < completed.count; i++) {
            if (!contains_text_ci(completed.items[i].title[0] ? completed.items[i].title : completed.items[i].filename,
                                 state->entity_search) &&
                !contains_text_ci(completed.items[i].author, state->entity_search)) continue;
            render_reading_book(ui, state, &completed.items[i]);
        }
    }
    mkt_book_list_free(&completed);
}

static bool contains_text_ci(const char *haystack, const char *needle) {
    if (!needle || !needle[0]) return true;
    if (!haystack) return false;
    for (const char *h = haystack; *h; h++) {
        const char *a = h;
        const char *b = needle;
        while (*a && *b) {
            char ca = *a, cb = *b;
            if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
            if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
            if (ca != cb) break;
            a++; b++;
        }
        if (!*b) return true;
    }
    return false;
}

static void browse_load_books(mkt_shell_state *state, const mkt_book_query *q, const char *title) {
    mkt_book_list_free(&state->browse_books);
    memset(&state->browse_books, 0, sizeof state->browse_books);
    free(state->browse_book_order);
    state->browse_book_order = NULL;
    mkt_search_info info;
    memset(&info, 0, sizeof info);
    (void)mkt_repo_search_books(state->db, q, &state->browse_books, &info);
    build_book_order(state, &state->browse_books, &state->browse_book_order);
    snprintf(state->browse_title, sizeof state->browse_title, "%s", title ? title : "");
    state->browse_showing_books = true;
}

static void authors_page(cui_ctx *ui, mkt_shell_state *state) {
    if (!state->has_root || !state->root_valid || !state->db) {
        cui_card(ui, .gap = 10, .max_width = 560) { cui_label(ui, mkt_tr(MKT_S_CATEGORIES_NO_ROOT)); }
        return;
    }
    if (!state->search_options_loaded) {
        if (mkt_repo_search_options(state->db, &state->search_options) == MKT_OK) state->search_options_loaded = true;
    }
    if (state->browse_showing_books) {
        if (cui_button(ui, mkt_tr(MKT_S_BACK), .icon = CUI_ICON_ARROW_LEFT, .size = CUI_SIZE_SM)) {
            state->browse_showing_books = false;
            mkt_book_list_free(&state->browse_books);
            memset(&state->browse_books, 0, sizeof state->browse_books);
            free(state->browse_book_order);
            state->browse_book_order = NULL;
        }
        cui_heading(ui, state->browse_title, 3);
        char count[64];
        snprintf(count, sizeof count, mkt_tr(MKT_S_CR_COUNT_FMT), (int)state->browse_books.count);
        cui_secondary(ui, count);
        if (state->browse_books.count == 0) cui_empty_state(ui, mkt_tr(MKT_S_LIBRARY_EMPTY_TITLE), .icon = CUI_ICON_USER);
        else library_book_list(ui, state, &state->browse_books, state->browse_book_order, false, 0);
        return;
    }
    cui_input(ui, "authors-search", state->entity_search, sizeof state->entity_search,
              .label = mkt_tr(MKT_S_SEARCH_AUTHORS), .width = CUI_FILL);
    if (state->search_options.authors.count == 0) {
        cui_empty_state(ui, mkt_tr(MKT_S_LIBRARY_EMPTY_TITLE), .icon = CUI_ICON_USER);
        return;
    }
    for (size_t i = 0; i < state->search_options.authors.count; i++) {
        mkt_filter_option *o = &state->search_options.authors.items[i];
        if (!contains_text_ci(o->label, state->entity_search)) continue;
        cui_card(ui, .gap = 6, .hoverable = true) {
            cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER, .width = CUI_FILL) {
                cui_icon(ui, CUI_ICON_USER, 18.0f, CUI_COLOR_ACCENT);
                cui_text(ui, o->label, .font = CUI_FONT_MEDIUM, .width = CUI_FILL);
                char cbuf[64];
                snprintf(cbuf, sizeof cbuf, "%d", o->count);
                cui_secondary(ui, cbuf);
            }
            if (cui_button(ui, mkt_tr(MKT_S_ENTITY_VIEW_BOOKS), .size = CUI_SIZE_SM)) {
                mkt_book_query q;
                mkt_book_query_clear(&q);
                q.author_id = o->id;
                browse_load_books(state, &q, o->label);
            }
        }
    }
}

static void publishers_page(cui_ctx *ui, mkt_shell_state *state) {
    if (!state->has_root || !state->root_valid || !state->db) {
        cui_card(ui, .gap = 10, .max_width = 560) { cui_label(ui, mkt_tr(MKT_S_CATEGORIES_NO_ROOT)); }
        return;
    }
    if (!state->search_options_loaded) {
        if (mkt_repo_search_options(state->db, &state->search_options) == MKT_OK) state->search_options_loaded = true;
    }
    if (state->browse_showing_books) {
        if (cui_button(ui, mkt_tr(MKT_S_BACK), .icon = CUI_ICON_ARROW_LEFT, .size = CUI_SIZE_SM)) {
            state->browse_showing_books = false;
            mkt_book_list_free(&state->browse_books);
            memset(&state->browse_books, 0, sizeof state->browse_books);
            free(state->browse_book_order);
            state->browse_book_order = NULL;
        }
        cui_heading(ui, state->browse_title, 3);
        char count[64];
        snprintf(count, sizeof count, mkt_tr(MKT_S_CR_COUNT_FMT), (int)state->browse_books.count);
        cui_secondary(ui, count);
        if (state->browse_books.count == 0) cui_empty_state(ui, mkt_tr(MKT_S_LIBRARY_EMPTY_TITLE), .icon = CUI_ICON_BUILDING_2);
        else library_book_list(ui, state, &state->browse_books, state->browse_book_order, false, 0);
        return;
    }
    cui_input(ui, "publishers-search", state->entity_search, sizeof state->entity_search,
              .label = mkt_tr(MKT_S_SEARCH_PUBLISHERS), .width = CUI_FILL);
    if (state->search_options.publishers.count == 0) {
        cui_empty_state(ui, mkt_tr(MKT_S_LIBRARY_EMPTY_TITLE), .icon = CUI_ICON_BUILDING_2);
        return;
    }
    for (size_t i = 0; i < state->search_options.publishers.count; i++) {
        mkt_filter_option *o = &state->search_options.publishers.items[i];
        if (!contains_text_ci(o->label, state->entity_search)) continue;
        cui_card(ui, .gap = 6, .hoverable = true) {
            cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER, .width = CUI_FILL) {
                cui_icon(ui, CUI_ICON_BUILDING_2, 18.0f, CUI_COLOR_ACCENT);
                cui_text(ui, o->label, .font = CUI_FONT_MEDIUM, .width = CUI_FILL);
                char cbuf[64];
                snprintf(cbuf, sizeof cbuf, "%d", o->count);
                cui_secondary(ui, cbuf);
            }
            if (cui_button(ui, mkt_tr(MKT_S_ENTITY_VIEW_BOOKS), .size = CUI_SIZE_SM)) {
                mkt_book_query q;
                mkt_book_query_clear(&q);
                q.publisher_id = o->id;
                browse_load_books(state, &q, o->label);
            }
        }
    }
}

static void countries_page(cui_ctx *ui, mkt_shell_state *state) {
    if (!state->has_root || !state->root_valid || !state->db) {
        cui_card(ui, .gap = 10, .max_width = 560) { cui_label(ui, mkt_tr(MKT_S_CATEGORIES_NO_ROOT)); }
        return;
    }
    if (!state->search_options_loaded) {
        if (mkt_repo_search_options(state->db, &state->search_options) == MKT_OK) state->search_options_loaded = true;
    }
    if (state->browse_showing_books) {
        if (cui_button(ui, mkt_tr(MKT_S_BACK), .icon = CUI_ICON_ARROW_LEFT, .size = CUI_SIZE_SM)) {
            state->browse_showing_books = false;
            mkt_book_list_free(&state->browse_books);
            memset(&state->browse_books, 0, sizeof state->browse_books);
            free(state->browse_book_order);
            state->browse_book_order = NULL;
        }
        cui_heading(ui, state->browse_title, 3);
        char count[64];
        snprintf(count, sizeof count, mkt_tr(MKT_S_CR_COUNT_FMT), (int)state->browse_books.count);
        cui_secondary(ui, count);
        if (state->browse_books.count == 0) cui_empty_state(ui, mkt_tr(MKT_S_LIBRARY_EMPTY_TITLE), .icon = CUI_ICON_GLOBE);
        else library_book_list(ui, state, &state->browse_books, state->browse_book_order, false, 0);
        return;
    }
    cui_input(ui, "countries-search", state->entity_search, sizeof state->entity_search,
              .label = mkt_tr(MKT_S_SEARCH_COUNTRIES), .width = CUI_FILL);
    if (state->search_options.countries.count == 0) {
        cui_empty_state(ui, mkt_tr(MKT_S_LIBRARY_EMPTY_TITLE), .icon = CUI_ICON_GLOBE);
        return;
    }
    for (size_t i = 0; i < state->search_options.countries.count; i++) {
        mkt_filter_option *o = &state->search_options.countries.items[i];
        if (!contains_text_ci(o->label, state->entity_search)) continue;
        cui_card(ui, .gap = 6, .hoverable = true) {
            cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER, .width = CUI_FILL) {
                cui_text(ui, o->label, .font = CUI_FONT_MEDIUM, .width = CUI_FILL);
                char cbuf[64];
                snprintf(cbuf, sizeof cbuf, "%d", o->count);
                cui_secondary(ui, cbuf);
            }
            if (cui_button(ui, mkt_tr(MKT_S_ENTITY_VIEW_BOOKS), .size = CUI_SIZE_SM)) {
                mkt_book_query q;
                mkt_book_query_clear(&q);
                snprintf(q.country, sizeof q.country, "%s", o->label);
                browse_load_books(state, &q, o->label);
            }
        }
    }
}

static void years_page(cui_ctx *ui, mkt_shell_state *state) {
    if (!state->has_root || !state->root_valid || !state->db) {
        cui_card(ui, .gap = 10, .max_width = 560) { cui_label(ui, mkt_tr(MKT_S_CATEGORIES_NO_ROOT)); }
        return;
    }
    if (!state->search_options_loaded) {
        if (mkt_repo_search_options(state->db, &state->search_options) == MKT_OK) state->search_options_loaded = true;
    }
    if (state->browse_showing_books) {
        if (cui_button(ui, mkt_tr(MKT_S_BACK), .icon = CUI_ICON_ARROW_LEFT, .size = CUI_SIZE_SM)) {
            state->browse_showing_books = false;
            mkt_book_list_free(&state->browse_books);
            memset(&state->browse_books, 0, sizeof state->browse_books);
            free(state->browse_book_order);
            state->browse_book_order = NULL;
        }
        cui_heading(ui, state->browse_title, 3);
        char count[64];
        snprintf(count, sizeof count, mkt_tr(MKT_S_CR_COUNT_FMT), (int)state->browse_books.count);
        cui_secondary(ui, count);
        if (state->browse_books.count == 0) cui_empty_state(ui, mkt_tr(MKT_S_LIBRARY_EMPTY_TITLE), .icon = CUI_ICON_CALENDAR);
        else library_book_list(ui, state, &state->browse_books, state->browse_book_order, false, 0);
        return;
    }
    cui_input(ui, "years-search", state->entity_search, sizeof state->entity_search,
              .label = mkt_tr(MKT_S_SEARCH_YEARS), .width = CUI_FILL);
    if (state->search_options.years.count == 0) {
        cui_empty_state(ui, mkt_tr(MKT_S_LIBRARY_EMPTY_TITLE), .icon = CUI_ICON_CALENDAR);
        return;
    }
    for (size_t i = 0; i < state->search_options.years.count; i++) {
        mkt_filter_option *o = &state->search_options.years.items[i];
        if (!contains_text_ci(o->label, state->entity_search)) continue;
        cui_card(ui, .gap = 6, .hoverable = true) {
            cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER, .width = CUI_FILL) {
                cui_text(ui, o->label, .font = CUI_FONT_MEDIUM, .width = CUI_FILL);
            }
            if (cui_button(ui, mkt_tr(MKT_S_ENTITY_VIEW_BOOKS), .size = CUI_SIZE_SM)) {
                char cbuf[64];
                snprintf(cbuf, sizeof cbuf, "%d", o->count);
                cui_secondary(ui, cbuf);
                mkt_book_query q;
                mkt_book_query_clear(&q);
                q.year = atoi(o->label);
                browse_load_books(state, &q, o->label);
            }
        }
    }
}

static void scan_card(cui_ctx *ui, mkt_shell_state *state) {
    if (!state->has_root || !state->root_valid || !state->db) return;
    bool running = state->scan_job != NULL;
    cui_card(ui, .gap = 10, .max_width = 720) {
        cui_row(ui, .gap = 8) {
            if (running) {
                if (cui_button(ui, mkt_tr(MKT_S_SCAN_CANCEL), .icon = CUI_ICON_X,
                               .variant = CUI_BUTTON_OUTLINE)) {
                    mkt_scan_job_cancel(state->scan_job);
                }
            } else {
                const char *label = state->has_scan_report
                    ? mkt_tr(MKT_S_SCAN_RESCAN) : mkt_tr(MKT_S_SCAN_BUTTON);
                if (cui_button(ui, label, .icon = CUI_ICON_SEARCH,
                               .variant = CUI_BUTTON_PRIMARY,
                               .disabled = state->import_job != NULL)) {
                    start_scan(state);
                }
            }
        }
        if (running) {
            cui_progress(ui, 0, .indeterminate = true, .label = mkt_tr(MKT_S_SCAN_RUNNING));
            char count[128];
            snprintf(count, sizeof count, mkt_tr(MKT_S_SCAN_PROGRESS_FMT),
                     (int)state->scan_report.files_found);
            cui_secondary(ui, count);
            if (state->scan_report.current[0] != '\0') {
                char line[1100];
                snprintf(line, sizeof line, mkt_tr(MKT_S_SCAN_CURRENT_FMT),
                         state->scan_report.current);
                cui_muted(ui, line);
            }
            char elapsed[64];
            snprintf(elapsed, sizeof elapsed, "Elapsed: %.2f s", mkt_now_seconds() - state->scan_start_seconds);
            cui_muted(ui, elapsed);
        } else if (state->has_scan_report) {
            char summary[512];
            if (state->scan_result != MKT_OK) {
                cui_text(ui, mkt_tr(MKT_S_SCAN_FAILED), .color = CUI_COLOR_DANGER);
            } else if (state->scan_report.cancelled) {
                snprintf(summary, sizeof summary, mkt_tr(MKT_S_SCAN_CANCELLED_FMT),
                         (int)state->scan_report.files_found);
                cui_secondary(ui, summary);
            } else {
                snprintf(summary, sizeof summary, mkt_tr(MKT_S_SCAN_DONE_FMT),
                         (int)state->scan_report.files_found,
                         (int)state->scan_report.books_added,
                         (int)state->scan_report.books_updated,
                         (int)state->scan_report.books_missing,
                         (int)state->scan_report.errors);
                cui_secondary(ui, summary);
            }
            if (state->scan_report.errors > 0 && state->scan_report.last_error[0] != '\0') {
                char line[700];
                snprintf(line, sizeof line, mkt_tr(MKT_S_SCAN_LAST_ERROR_FMT),
                         state->scan_report.last_error);
                cui_muted(ui, line);
            }
            if (state->scan_report.errors > 0) {
                if (cui_button(ui, mkt_tr(MKT_S_SCAN_VIEW_ERRORS),
                               .variant = CUI_BUTTON_OUTLINE)) {
                    mkt_scan_error_list_free(&state->scan_errors);
                    if (state->db) {
                        mkt_repo_scan_errors_list(state->db, &state->scan_errors);
                    }
                    state->scan_errors_open = true;
                }
            }
            if (state->scan_has_elapsed) {
                char line[128];
                snprintf(line, sizeof line, "Scan took %.2f seconds.", state->scan_elapsed_seconds);
                cui_muted(ui, line);
            }
        }
    }

    if (state->scan_errors_open) {
        bool open = true;
        cui_dialog(ui, mkt_tr(MKT_S_SCAN_ERRORS_TITLE), &open, .width = 640) {
            cui_scroll(ui, .id = "scan-errors-scroll", .height = CUI_PX(320)) {
                cui_column(ui, .gap = 6, .width = CUI_FILL) {
                    if (state->scan_errors.count == 0) {
                        cui_muted(ui, "No scan errors.");
                    } else {
                        for (size_t i = 0; i < state->scan_errors.count; i++) {
                            char line[1600];
                            if (state->scan_errors.items[i].rel_path[0] != '\0') {
                                snprintf(line, sizeof line, "%s - %s",
                                         state->scan_errors.items[i].rel_path,
                                         state->scan_errors.items[i].message);
                            } else {
                                snprintf(line, sizeof line, "%s",
                                         state->scan_errors.items[i].message);
                            }
                            cui_text(ui, line);
                        }
                    }
                }
            }
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_BOOK_CLOSE))) {
                    open = false;
                }
            }
        }
        if (!open) {
            state->scan_errors_open = false;
            mkt_scan_error_list_free(&state->scan_errors);
        }
    }
}

/* ------------------------------------------------------------------------ */
/* Categories page                                                           */
/* ------------------------------------------------------------------------ */

static const mkt_category *find_category(const mkt_shell_state *state, long long id) {
    for (size_t i = 0; i < state->cats.count; i++) {
        if (state->cats.items[i].id == id) return &state->cats.items[i];
    }
    return NULL;
}

/* All indexed books in a category and its sub-categories; 0 is Uncategorized
 * (books directly in the library root). */
static size_t category_book_count(const mkt_shell_state *state, long long id) {
    if (!state || !state->cat_counts) return 0;
    if (id == 0) return state->cat_counts_count > 0 ? state->cat_counts[0] : 0;
    for (size_t i = 0; i < state->cats.count; i++) {
        if (state->cats.items[i].id == id) {
            return i + 1 < state->cat_counts_count ? state->cat_counts[i + 1] : 0;
        }
    }
    return 0;
}

static bool category_has_children(const mkt_shell_state *state, long long id) {
    for (size_t i = 0; i < state->cats.count; i++) {
        if (state->cats.items[i].parent_id == id) return true;
    }
    return false;
}

static void render_category_node(cui_ctx *ui, mkt_shell_state *state, size_t index,
                                 category_tile_action *action) {
    if (index >= state->cats.count || index >= state->expanded_count) return;
    mkt_category *cat = &state->cats.items[index];
    bool has_children = category_has_children(state, cat->id);
    char shown[400];
    char label[520];
    snprintf(shown, sizeof shown, mkt_tr(MKT_S_CATEGORY_TREE_LABEL_FMT), cat->name,
             (int)category_book_count(state, cat->id));
    snprintf(label, sizeof label, "%s###category-%lld", shown, cat->id);
    bool is_open = cui_tree_begin(ui, label,
                                  has_children ? &state->expanded[index] : NULL,
                                  &(cui_tree_opts){
                                      .icon = CUI_ICON_FOLDER,
                                      .leaf = !has_children,
                                      .selected = state->selected_id == cat->id
                                  });
    /* The tree node is the last component right after cui_tree_begin, so the
     * context menu anchors to that row before its children are rendered. */
    char context_id[80];
    snprintf(context_id, sizeof context_id, "category-list-context-%lld", cat->id);
    cui_context_menu(ui, context_id) {
        category_card_menu_items(ui, state, cat->id, action);
    }
    state->built_categories++;
    if (cui_tree_clicked(ui)) {
        double now = cui_time(ui);
        if (state->last_category_click_id == cat->id &&
            (now - state->last_category_click_time) < 0.4) {
            state->selected_id = cat->id;
            action->kind = MKT_CATEGORY_ACTION_OPEN;
            action->id = cat->id;
            state->last_category_click_id = 0;
        } else {
            state->selected_id = cat->id;
            state->last_category_click_id = cat->id;
            state->last_category_click_time = now;
        }
    }
    if (is_open && has_children) {
        for (size_t i = 0; i < state->cats.count; i++) {
            if (state->cats.items[i].parent_id == cat->id) {
                render_category_node(ui, state, i, action);
            }
        }
        cui_tree_end(ui);
    }
}

static void open_new_category_dialog(mkt_shell_state *state) {
    state->dialog = MKT_DIALOG_NEW_CATEGORY;
    state->dialog_input[0] = '\0';
    state->dialog_error[0] = '\0';
    state->dialog_inside = state->selected_id != 0;
}

static void open_rename_category_dialog(mkt_shell_state *state) {
    const mkt_category *cat = find_category(state, state->selected_id);
    if (!cat) return;
    state->dialog = MKT_DIALOG_RENAME_CATEGORY;
    snprintf(state->dialog_input, sizeof state->dialog_input, "%s", cat->name);
    state->dialog_error[0] = '\0';
}

static void open_delete_category_dialog(mkt_shell_state *state) {
    if (!find_category(state, state->selected_id)) return;
    state->dialog = MKT_DIALOG_DELETE_CATEGORY;
    state->dialog_error[0] = '\0';
}

static void submit_new_category(mkt_shell_state *state) {
    const mkt_category *parent = state->dialog_inside
        ? find_category(state, state->selected_id) : NULL;
    mkt_error err = mkt_library_create_category(state->db, state->root,
                                                parent ? parent->rel_path : NULL,
                                                state->dialog_input);
    if (err != MKT_OK) {
        snprintf(state->dialog_error, sizeof state->dialog_error, "%s", category_error_text(err));
        return;
    }
    state->dialog = MKT_DIALOG_NONE;
    mkt_shell_refresh_library(state);
    set_message(state, false, mkt_tr(MKT_S_CATEGORY_CREATED));
}

static void submit_rename_category(mkt_shell_state *state) {
    mkt_error err = mkt_library_rename_category(state->db, state->root,
                                                state->selected_id, state->dialog_input);
    if (err != MKT_OK) {
        snprintf(state->dialog_error, sizeof state->dialog_error, "%s", category_error_text(err));
        return;
    }
    state->dialog = MKT_DIALOG_NONE;
    mkt_shell_refresh_library(state);
    set_message(state, false, mkt_tr(MKT_S_CATEGORY_RENAMED));
}

static void submit_delete_category(mkt_shell_state *state) {
    mkt_error err = mkt_library_delete_category(state->db, state->root, state->selected_id);
    if (err != MKT_OK) {
        snprintf(state->dialog_error, sizeof state->dialog_error, "%s", category_error_text(err));
        return;
    }
    state->dialog = MKT_DIALOG_NONE;
    state->selected_id = 0;
    mkt_shell_refresh_library(state);
    set_message(state, false, mkt_tr(MKT_S_CATEGORY_DELETED));
}

static void submit_new_tag(mkt_shell_state *state) {
    long long id = 0;
    if (mkt_repo_tags_get_or_create(state->db, state->dialog_input, &id) != MKT_OK || id <= 0) {
        snprintf(state->dialog_error, sizeof state->dialog_error, "%s", "Could not create the tag.");
        return;
    }
    state->tag_name_field_active = false;
    state->dialog = MKT_DIALOG_NONE;
    mkt_shell_refresh_library(state);
    set_message(state, false, mkt_tr(MKT_S_METADATA_SAVED));
}

static void submit_rename_tag(mkt_shell_state *state) {
    if (mkt_repo_tags_rename(state->db, state->tag_dialog_id, state->dialog_input) != MKT_OK) {
        snprintf(state->dialog_error, sizeof state->dialog_error, "%s", "Could not rename the tag.");
        return;
    }
    state->tag_name_field_active = false;
    state->dialog = MKT_DIALOG_NONE;
    state->tag_dialog_id = 0;
    mkt_shell_refresh_library(state);
    set_message(state, false, mkt_tr(MKT_S_CATEGORY_RENAMED));
}

static void submit_delete_tag(mkt_shell_state *state) {
    if (mkt_repo_tags_delete(state->db, state->tag_dialog_id) != MKT_OK) {
        snprintf(state->dialog_error, sizeof state->dialog_error, "%s", "Could not delete the tag.");
        return;
    }
    state->dialog = MKT_DIALOG_NONE;
    if (state->selected_tag_id == state->tag_dialog_id) state->selected_tag_id = 0;
    state->tag_dialog_id = 0;
    mkt_shell_refresh_library(state);
    set_message(state, false, mkt_tr(MKT_S_CATEGORY_DELETED));
}

static void submit_new_collection(mkt_shell_state *state) {
    long long id = 0;
    if (mkt_repo_collections_get_or_create(state->db, state->collection_dialog_input,
                                          NULL, &id) != MKT_OK || id <= 0) {
        snprintf(state->dialog_error, sizeof state->dialog_error, "%s", "Could not create the collection.");
        return;
    }
    state->collection_name_field_active = false;
    state->dialog = MKT_DIALOG_NONE;
    mkt_shell_refresh_library(state);
    set_message(state, false, mkt_tr(MKT_S_METADATA_SAVED));
}

static void submit_rename_collection(mkt_shell_state *state) {
    if (mkt_repo_collections_rename(state->db, state->collection_dialog_id,
                                    state->collection_dialog_input) != MKT_OK) {
        snprintf(state->dialog_error, sizeof state->dialog_error, "%s", "Could not rename the collection.");
        return;
    }
    state->collection_name_field_active = false;
    state->dialog = MKT_DIALOG_NONE;
    state->collection_dialog_id = 0;
    mkt_shell_refresh_library(state);
    set_message(state, false, mkt_tr(MKT_S_CATEGORY_RENAMED));
}

static void submit_delete_collection(mkt_shell_state *state) {
    if (mkt_repo_collections_delete(state->db, state->collection_dialog_id) != MKT_OK) {
        snprintf(state->dialog_error, sizeof state->dialog_error, "%s", "Could not delete the collection.");
        return;
    }
    state->dialog = MKT_DIALOG_NONE;
    if (state->selected_collection_id == state->collection_dialog_id) state->selected_collection_id = 0;
    state->collection_dialog_id = 0;
    mkt_shell_refresh_library(state);
    set_message(state, false, mkt_tr(MKT_S_CATEGORY_DELETED));
}

static void submit_new_reading_list(mkt_shell_state *state) {
    long long id = 0;
    if (mkt_repo_reading_lists_get_or_create(state->db, state->reading_list_dialog_input,
                                            NULL, &id) != MKT_OK || id <= 0) {
        snprintf(state->dialog_error, sizeof state->dialog_error, "%s", "Could not create the reading list.");
        return;
    }
    state->reading_list_name_field_active = false;
    state->dialog = MKT_DIALOG_NONE;
    mkt_shell_refresh_library(state);
    set_message(state, false, mkt_tr(MKT_S_METADATA_SAVED));
}

static void submit_rename_reading_list(mkt_shell_state *state) {
    if (mkt_repo_reading_lists_rename(state->db, state->reading_list_dialog_id,
                                      state->reading_list_dialog_input) != MKT_OK) {
        snprintf(state->dialog_error, sizeof state->dialog_error, "%s", "Could not rename the reading list.");
        return;
    }
    state->reading_list_name_field_active = false;
    state->dialog = MKT_DIALOG_NONE;
    state->reading_list_dialog_id = 0;
    mkt_shell_refresh_library(state);
    set_message(state, false, mkt_tr(MKT_S_CATEGORY_RENAMED));
}

static void submit_delete_reading_list(mkt_shell_state *state) {
    if (mkt_repo_reading_lists_delete(state->db, state->reading_list_dialog_id) != MKT_OK) {
        snprintf(state->dialog_error, sizeof state->dialog_error, "%s", "Could not delete the reading list.");
        return;
    }
    state->dialog = MKT_DIALOG_NONE;
    if (state->selected_reading_list_id == state->reading_list_dialog_id) state->selected_reading_list_id = 0;
    state->reading_list_dialog_id = 0;
    mkt_shell_refresh_library(state);
    set_message(state, false, mkt_tr(MKT_S_CATEGORY_DELETED));
}

/* Paste the cut or copied book into the category selected in the tree. */
static void clipboard_paste_card(cui_ctx *ui, mkt_shell_state *state) {
    if (!state->has_root || !state->root_valid || !state->db) return;
    const mkt_book_list_item *cb = find_book(state, state->clipboard_book_id);
    if (!cb) return;
    long long clip_id = cb->id;
    char clip_name[256];
    snprintf(clip_name, sizeof clip_name, "%s", cb->filename);
    char clip_rel[1024];
    snprintf(clip_rel, sizeof clip_rel, "%s", cb->rel_path);
    bool clip_cut = state->clipboard_cut;
    const mkt_category *target = find_category(state, state->selected_id);
    char dest_rel[1024];
    dest_rel[0] = '\0';
    if (target) snprintf(dest_rel, sizeof dest_rel, "%s", target->rel_path);
    char dest_text[1024];
    if (dest_rel[0]) snprintf(dest_text, sizeof dest_text, "%s", dest_rel);
    else snprintf(dest_text, sizeof dest_text, "%s", mkt_tr(MKT_S_CATEGORIES_UNCATEGORIZED));
    bool busy = shell_busy(state);

    cui_card(ui, .gap = 8, .max_width = 900) {
        cui_label(ui, mkt_tr(MKT_S_BOOK_CLIPBOARD_TITLE));
        char line[400];
        if (clip_cut) {
            snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_CLIPBOARD_CUT_FMT), clip_name);
        } else {
            snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_CLIPBOARD_COPY_FMT), clip_name);
        }
        cui_secondary(ui, line);
        char label[600];
        snprintf(label, sizeof label, mkt_tr(MKT_S_BOOK_PASTE_HERE_FMT), clip_name, dest_text);
        if (cui_button(ui, label, .icon = CUI_ICON_CLIPBOARD,
                       .variant = CUI_BUTTON_PRIMARY, .size = CUI_SIZE_SM,
                       .disabled = busy)) {
            begin_book_op(state, clip_id, clip_rel, dest_rel,
                          clip_cut ? MKT_IMPORT_MOVE : MKT_IMPORT_COPY);
        }
    }
}

/* Open the category page for a category id in the Categories page. */
static void open_category_page_from_list(mkt_shell_state *state, long long category_id) {
    mkt_shell_open_category_page(state, category_id);
    state->page = MKT_PAGE_CATEGORIES;
    state->dialog = MKT_DIALOG_NONE;
}

static void categories_grid(cui_ctx *ui, mkt_shell_state *state) {
    category_tile_action action;
    memset(&action, 0, sizeof action);
    cui_box(ui, .dir = CUI_GRID, .columns = 4, .min_column_width = 200, .gap = 12,
            .width = CUI_FILL) {
        category_tile(ui, state, 0, mkt_tr(MKT_S_CATEGORIES_UNCATEGORIZED), "",
                      category_book_count(state, 0), &action);
        /* The Categories page lists main categories only; sub-categories
         * appear on their parent's category page. */
        for (size_t i = 0; i < state->cats.count; i++) {
            const mkt_category *cat = &state->cats.items[i];
            if (cat->parent_id != 0) continue;
            category_tile(ui, state, cat->id, cat->name, "",
                          category_book_count(state, cat->id), &action);
        }
    }
    if (state->cats.count == 0) cui_secondary(ui, mkt_tr(MKT_S_CATEGORIES_EMPTY));
    if (action.kind == MKT_CATEGORY_ACTION_OPEN) {
        state->selected_id = action.id;
        open_category_page_from_list(state, action.id);
        cui_scroll_to(ui, "categories-scroll", 0.0f);
    } else {
        run_category_card_action(state, &action);
    }
}

static void categories_list(cui_ctx *ui, mkt_shell_state *state) {
    category_tile_action action;
    memset(&action, 0, sizeof action);
    cui_card(ui, .gap = 4, .max_width = 900) {
        /* Books that sit directly in the library root have no category. */
        size_t uncategorized_count = category_book_count(state, 0);
        char shown[160];
        char label[224];
        snprintf(shown, sizeof shown, mkt_tr(MKT_S_CATEGORY_TREE_LABEL_FMT),
                 mkt_tr(MKT_S_CATEGORIES_UNCATEGORIZED), (int)uncategorized_count);
        snprintf(label, sizeof label, "%s###category-0", shown);
        cui_tree_begin(ui, label, NULL,
                       &(cui_tree_opts){
                           .icon = CUI_ICON_INBOX,
                           .leaf = true,
                           .selected = state->selected_id == 0
                       });
        cui_context_menu(ui, "category-list-context-0") {
            category_card_menu_items(ui, state, 0, &action);
        }
        state->built_categories++;
        if (cui_tree_clicked(ui)) {
            double now = cui_time(ui);
            if (state->last_category_click_id == 0 &&
                (now - state->last_category_click_time) < 0.4) {
                state->selected_id = 0;
                action.kind = MKT_CATEGORY_ACTION_OPEN;
                action.id = 0;
                state->last_category_click_id = -1;
            } else {
                state->selected_id = 0;
                state->last_category_click_id = 0;
                state->last_category_click_time = now;
            }
        }
        if (state->cats.count == 0) {
            cui_secondary(ui, mkt_tr(MKT_S_CATEGORIES_EMPTY));
        } else {
            for (size_t i = 0; i < state->cats.count; i++) {
                if (state->cats.items[i].parent_id == 0) {
                    render_category_node(ui, state, i, &action);
                }
            }
        }
        char uncategorized[160];
        snprintf(uncategorized, sizeof uncategorized,
                 mkt_tr(MKT_S_CATEGORIES_UNCATEGORIZED_COUNT_FMT), (int)uncategorized_count);
        cui_secondary(ui, uncategorized);
    }
    if (action.kind == MKT_CATEGORY_ACTION_OPEN) {
        state->selected_id = action.id;
        open_category_page_from_list(state, action.id);
        cui_scroll_to(ui, "categories-scroll", 0.0f);
    } else {
        run_category_card_action(state, &action);
    }
}

/* Categories page view switcher: Grid and List. */
static void categories_toolbar(cui_ctx *ui, mkt_shell_state *state) {
    const char *view_items[MKT_CATEGORIES_VIEW_COUNT];
    for (int i = 0; i < MKT_CATEGORIES_VIEW_COUNT; i++) {
        view_items[i] = mkt_tr(g_categories_view_label_ids[i]);
    }
    int view = (int)state->categories_view;
    if (view < 0 || view >= MKT_CATEGORIES_VIEW_COUNT) view = MKT_CATEGORIES_VIEW_GRID;
    cui_row(ui, .gap = 12, .align = CUI_ALIGN_CENTER, .wrap = true, .width = CUI_FILL) {
        if (cui_segmented(ui, "categories-view", view_items, MKT_CATEGORIES_VIEW_COUNT,
                          &view, .icons = g_categories_view_icons, .size = CUI_SIZE_SM)) {
            (void)mkt_shell_set_categories_view(state, (mkt_categories_view)view);
            cui_scroll_to(ui, "categories-scroll", 0.0f);
        }
    }
}

static void categories_page(cui_ctx *ui, mkt_shell_state *state) {
    state->built_books = 0;
    state->built_categories = 0;
    if (state->category_page_open) {
        if (state->message[0] != '\0') {
            if (state->message_error) cui_text(ui, state->message, .color = CUI_COLOR_DANGER);
            else cui_secondary(ui, state->message);
        }
        category_page(ui, state);
        return;
    }
    if (!state->has_root) {
        cui_card(ui, .gap = 8, .max_width = 560) {
            cui_secondary(ui, mkt_tr(MKT_S_CATEGORIES_NO_ROOT));
        }
        return;
    }
    if (!state->root_valid) {
        cui_card(ui, .gap = 8, .max_width = 620) {
            cui_text(ui, mkt_tr(MKT_S_LIBRARY_INVALID_ROOT), .color = CUI_COLOR_DANGER);
        }
        return;
    }

    if (state->message[0] != '\0') {
        if (state->message_error) cui_text(ui, state->message, .color = CUI_COLOR_DANGER);
        else cui_secondary(ui, state->message);
    }

    clipboard_paste_card(ui, state);
    categories_toolbar(ui, state);

    switch (state->categories_view) {
    case MKT_CATEGORIES_VIEW_LIST:
        categories_list(ui, state);
        break;
    case MKT_CATEGORIES_VIEW_GRID:
    default:
        categories_grid(ui, state);
        break;
    }
}

/* ------------------------------------------------------------------------ */
/* Dialogs                                                                   */
/* ------------------------------------------------------------------------ */

static void settings_page(cui_ctx *ui, mkt_shell_state *state) {
    /* Poll font download completion. */
    if (state->font_download_done) {
#ifdef _WIN32
        if (state->font_download_thread) {
            WaitForSingleObject(state->font_download_thread, INFINITE);
            CloseHandle(state->font_download_thread);
            state->font_download_thread = NULL;
        }
#endif
        EnterCriticalSection(&g_font_dl_lock);
        bool ok = state->font_download_success;
        state->font_download_done = false;
        LeaveCriticalSection(&g_font_dl_lock);
        if (ok) {
            set_message(state, false, mkt_tr(MKT_S_SETTINGS_FONT_DOWNLOAD_DONE));
            mkt_ui_apply_fonts(ui, state);
        } else {
            set_message(state, true, mkt_tr(MKT_S_SETTINGS_FONT_DOWNLOAD_FAILED));
        }
    }
    cui_card(ui, .gap = 4, .width = CUI_FILL) {
        /* Library */
        cui_card(ui, .gap = 6, .width = CUI_FILL) {
            cui_label(ui, mkt_tr(MKT_S_SETTINGS_LIBRARY_TITLE));
            cui_secondary(ui, mkt_tr(MKT_S_SETTINGS_LIBRARY_DESC));
            if (state->has_root && state->root_valid) {
                cui_text(ui, state->root, .selectable = true);
                if (cui_button(ui, mkt_tr(MKT_S_LIBRARY_CHANGE), .icon = CUI_ICON_FOLDER_OPEN)) {
                    choose_library_folder(state);
                }
            } else if (state->has_root) {
                cui_text(ui, mkt_tr(MKT_S_LIBRARY_INVALID_ROOT), .color = CUI_COLOR_DANGER);
                cui_secondary(ui, state->root);
                if (cui_button(ui, mkt_tr(MKT_S_LIBRARY_CHOOSE), .icon = CUI_ICON_FOLDER_OPEN,
                               .variant = CUI_BUTTON_PRIMARY)) {
                    choose_library_folder(state);
                }
            } else {
                cui_secondary(ui, mkt_tr(MKT_S_LIBRARY_NO_ROOT_TEXT));
                if (cui_button(ui, mkt_tr(MKT_S_LIBRARY_CHOOSE), .icon = CUI_ICON_FOLDER_OPEN,
                               .variant = CUI_BUTTON_PRIMARY)) {
                    choose_library_folder(state);
                }
            }
        }

        cui_gap(ui, 2);
        cui_separator(ui);
        cui_gap(ui, 2);
        /* Language */
        cui_card(ui, .gap = 10, .width = CUI_FILL) {
            cui_text(ui, mkt_tr(MKT_S_SETTINGS_LANGUAGE), .font = CUI_FONT_DISPLAY);
            static const char *lang_labels[] = { "English", "العربية" };
            int lang_choice = state->ui_language;
            if (cui_segmented(ui, "language", lang_labels, 2, &lang_choice)) {
                state->ui_language = lang_choice;
                if (state->db) mkt_settings_set(state->db, MKT_SETTINGS_KEY_UI_LANGUAGE,
                                                lang_choice ? "ar" : "en");
                mkt_ui_apply_fonts(ui, state);
            }
        }

        cui_gap(ui, 4);
        cui_text(ui, mkt_tr(MKT_S_SETTINGS_FONTS), .font = CUI_FONT_DISPLAY);
        cui_gap(ui, 2);
        {
            static char labels_en[64][128];
            int picked = 0;
            int count = 1 + (int)mkt_font_catalog_count_lang(0);
            snprintf(labels_en[0], sizeof labels_en[0], "%s", mkt_tr(MKT_S_SETTINGS_FONT_SYSTEM_DEFAULT));
            size_t idx = 1;
            for (size_t i = 0; i < mkt_font_catalog_count(); i++) {
                const mkt_font_entry *e = mkt_font_catalog_at(i);
                if (!e || e->language != 0) continue;
                snprintf(labels_en[idx], sizeof labels_en[idx], "%s", e->family);
                if (state->font_en[0] && strcmp(state->font_en, e->family) == 0) picked = (int)idx;
                idx++;
            }
            static const char *ptrs[64];
            for (int i = 0; i < count; i++) ptrs[i] = labels_en[i];
            bool font_changed = false;
            cui_row(ui, .gap = 8, .align = CUI_ALIGN_END) {
            if (cui_select(ui, "font-en", ptrs, count, &picked, .label = mkt_tr(MKT_S_SETTINGS_LANG_EN), .width = CUI_PX(320))) {
                if (picked == 0) {
                    state->font_en[0] = '\0';
                    if (state->db) mkt_settings_set(state->db, MKT_SETTINGS_KEY_FONT_EN, "");
                    font_changed = true;
                } else {
                    const mkt_font_entry *e = mkt_font_catalog_find(ptrs[picked]);
                    if (e) {
                        char path[2048];
                        if (mkt_font_cache_path(e->family, e->filename, path, sizeof path)) {
                            char base[1024]; mkt_data_dir(base, sizeof base);
                            char fonts[1200]; mkt_path_join(base, "fonts", fonts, sizeof fonts);
                            mkt_dir_create(base); mkt_dir_create(fonts);
                            char famdir[1200]; mkt_path_join(fonts, e->family, famdir, sizeof famdir);
                            mkt_dir_create(famdir);
                            FILE *f = fopen(path, "rb");
                            bool have = (f != NULL);
                            if (f) fclose(f);
                            if (have) {
                                snprintf(state->font_en, sizeof state->font_en, "%s", e->family);
                                if (state->db) mkt_settings_set(state->db, MKT_SETTINGS_KEY_FONT_EN, e->family);
                                font_changed = true;
                            } else {
                                /* Download asynchronously with progress. */
                                if (!state->font_download_active) {
                                    EnterCriticalSection(&g_font_dl_lock);
                                    snprintf(state->font_download_url, sizeof state->font_download_url,
                                             "%s", e->url);
                                    snprintf(state->font_download_path, sizeof state->font_download_path,
                                             "%s", path);
                                    snprintf(state->font_download_family, sizeof state->font_download_family,
                                             "%s", e->family);
                                    state->font_download_lang = 0;
                                    state->font_download_progress = 0.0f;
                                    state->font_download_failed = false;
                                    state->font_download_done = false;
                                    state->font_download_success = false;
                                    state->font_download_active = true;
                                    LeaveCriticalSection(&g_font_dl_lock);
#ifdef _WIN32
                                    state->font_download_thread = CreateThread(NULL, 0,
                                            font_download_worker, state, 0, NULL);
                                    if (!state->font_download_thread) {
                                        EnterCriticalSection(&g_font_dl_lock);
                                        state->font_download_active = false;
                                        state->font_download_failed = true;
                                        state->font_download_done = true;
                                        LeaveCriticalSection(&g_font_dl_lock);
                                    }
#else
                                    /* Fallback: synchronous. */
                                    if (mkt_http_download(e->url, path)) {
                                        snprintf(state->font_en, sizeof state->font_en, "%s", e->family);
                                        if (state->db) mkt_settings_set(state->db, MKT_SETTINGS_KEY_FONT_EN, e->family);
                                        font_changed = true;
                                    } else {
                                        set_message(state, true, mkt_tr(MKT_S_SETTINGS_FONT_DOWNLOAD_FAILED));
                                    }
#endif
                                }
                            }
                        }
                    }
                }
                if (font_changed) mkt_ui_apply_fonts(ui, state);
            }
            cui_push_id(ui, "font-en-default");
            if (cui_button(ui, mkt_tr(MKT_S_SETTINGS_FONT_DEFAULT_BTN), .size = CUI_SIZE_MD, .width = CUI_PX(110))) {
                state->font_en[0] = '\0';
                if (state->db) mkt_settings_set(state->db, MKT_SETTINGS_KEY_FONT_EN, "");
                picked = 0;
                /* Explicitly switch English font to Inter. */
                if (g_default_captured) {
                    cui_font_set_role(ui, CUI_FONT_BODY, g_default_body);
                    cui_font_set_role(ui, CUI_FONT_MEDIUM, g_default_medium);
                    cui_font_set_role(ui, CUI_FONT_DISPLAY, g_default_display);
                }
                mkt_ui_apply_fonts(ui, state);
                set_message(state, false, "Font reset to default");
            }
            cui_pop_id(ui);
            } /* row */
        }

        cui_gap(ui, 4);
        {
            static char labels_ar[64][128];
            int picked = 0;
            int count = 1 + (int)mkt_font_catalog_count_lang(1);
            snprintf(labels_ar[0], sizeof labels_ar[0], "%s", mkt_tr(MKT_S_SETTINGS_FONT_SYSTEM_DEFAULT));
            size_t idx = 1;
            for (size_t i = 0; i < mkt_font_catalog_count(); i++) {
                const mkt_font_entry *e = mkt_font_catalog_at(i);
                if (!e || e->language != 1) continue;
                snprintf(labels_ar[idx], sizeof labels_ar[idx], "%s", e->family);
                if (state->font_ar[0] && strcmp(state->font_ar, e->family) == 0) picked = (int)idx;
                idx++;
            }
            static const char *ptrs[64];
            for (int i = 0; i < count; i++) ptrs[i] = labels_ar[i];
            bool font_changed = false;
            cui_row(ui, .gap = 8, .align = CUI_ALIGN_END) {
            if (cui_select(ui, "font-ar", ptrs, count, &picked, .label = mkt_tr(MKT_S_SETTINGS_LANG_AR), .width = CUI_PX(320))) {
                if (picked == 0) {
                    state->font_ar[0] = '\0';
                    if (state->db) mkt_settings_set(state->db, MKT_SETTINGS_KEY_FONT_AR, "");
                    font_changed = true;
                } else {
                    const mkt_font_entry *e = mkt_font_catalog_find(ptrs[picked]);
                    if (e) {
                        char path[2048];
                        if (mkt_font_cache_path(e->family, e->filename, path, sizeof path)) {
                            char base[1024]; mkt_data_dir(base, sizeof base);
                            char fonts[1200]; mkt_path_join(base, "fonts", fonts, sizeof fonts);
                            mkt_dir_create(base); mkt_dir_create(fonts);
                            char famdir[1200]; mkt_path_join(fonts, e->family, famdir, sizeof famdir);
                            mkt_dir_create(famdir);
                            FILE *f = fopen(path, "rb");
                            bool have = (f != NULL);
                            if (f) fclose(f);
                            if (have) {
                                snprintf(state->font_ar, sizeof state->font_ar, "%s", e->family);
                                if (state->db) mkt_settings_set(state->db, MKT_SETTINGS_KEY_FONT_AR, e->family);
                                font_changed = true;
                            } else {
                                if (!state->font_download_active) {
                                    EnterCriticalSection(&g_font_dl_lock);
                                    snprintf(state->font_download_url, sizeof state->font_download_url,
                                             "%s", e->url);
                                    snprintf(state->font_download_path, sizeof state->font_download_path,
                                             "%s", path);
                                    snprintf(state->font_download_family, sizeof state->font_download_family,
                                             "%s", e->family);
                                    state->font_download_lang = 1;
                                    state->font_download_progress = 0.0f;
                                    state->font_download_failed = false;
                                    state->font_download_done = false;
                                    state->font_download_success = false;
                                    state->font_download_active = true;
                                    LeaveCriticalSection(&g_font_dl_lock);
#ifdef _WIN32
                                    state->font_download_thread = CreateThread(NULL, 0,
                                            font_download_worker, state, 0, NULL);
                                    if (!state->font_download_thread) {
                                        EnterCriticalSection(&g_font_dl_lock);
                                        state->font_download_active = false;
                                        state->font_download_failed = true;
                                        state->font_download_done = true;
                                        LeaveCriticalSection(&g_font_dl_lock);
                                    }
#else
                                    if (mkt_http_download(e->url, path)) {
                                        snprintf(state->font_ar, sizeof state->font_ar, "%s", e->family);
                                        if (state->db) mkt_settings_set(state->db, MKT_SETTINGS_KEY_FONT_AR, e->family);
                                        font_changed = true;
                                    } else {
                                        set_message(state, true, mkt_tr(MKT_S_SETTINGS_FONT_DOWNLOAD_FAILED));
                                    }
#endif
                                }
                            }
                        }
                    }
                }
                if (font_changed) mkt_ui_apply_fonts(ui, state);
            }
            cui_push_id(ui, "font-ar-default");
            if (cui_button(ui, mkt_tr(MKT_S_SETTINGS_FONT_DEFAULT_BTN), .size = CUI_SIZE_MD, .width = CUI_PX(110))) {
                state->font_ar[0] = '\0';
                if (state->db) mkt_settings_set(state->db, MKT_SETTINGS_KEY_FONT_AR, "");
                picked = 0;
                mkt_ui_apply_fonts(ui, state);
                set_message(state, false, "Font reset to default");
            }
            cui_pop_id(ui);
            } /* row */
        }
        cui_gap(ui, 4);
        if (state->font_download_active) {
            char line[128];
            if (state->font_download_progress >= 0.0f)
                snprintf(line, sizeof line, "Downloading... %d%%",
                         (int)(state->font_download_progress * 100.0f));
            else
                snprintf(line, sizeof line, "Downloading...");
            cui_secondary(ui, line);
        }
        cui_text(ui, mkt_tr(MKT_S_SETTINGS_FONT_SIZE), .font = CUI_FONT_MEDIUM);
        {
            float sz = (float)state->font_size;
            if (cui_slider(ui, "##font-size", &sz, 50.0f, 200.0f, .step = 1.0f, .show_value = true, .format = "%.0f%%")) {
                state->font_size = (int)sz;
                if (state->font_size < 50) state->font_size = 50;
                if (state->font_size > 200) state->font_size = 200;
                if (state->db) {
                    char buf[16];
                    snprintf(buf, sizeof buf, "%d", state->font_size);
                    mkt_settings_set(state->db, MKT_SETTINGS_KEY_FONT_SIZE, buf);
                }
                mkt_ui_apply_fonts(ui, state);
            }
        }

        cui_gap(ui, 2);
        cui_separator(ui);
        cui_gap(ui, 2);
        /* Appearance: theme + reader palette */
        cui_card(ui, .gap = 10, .width = CUI_FILL) {
            cui_text(ui, mkt_tr(MKT_S_SETTINGS_APPEARANCE), .font = CUI_FONT_DISPLAY);
            const char *theme_labels[] = { mkt_tr(MKT_S_SETTINGS_THEME_LIGHT), mkt_tr(MKT_S_SETTINGS_THEME_DARK), mkt_tr(MKT_S_SETTINGS_THEME_SYSTEM) };
            int theme_choice = state->follow_system_theme ? 2 : (state->theme_mode ? 1 : 0);
            if (cui_segmented(ui, "theme", theme_labels, 3, &theme_choice)) {
                if (theme_choice == 2) {
                    state->follow_system_theme = true;
                    if (state->db) mkt_settings_set(state->db, MKT_SETTINGS_KEY_FOLLOW_SYSTEM, "1");
                } else {
                    state->follow_system_theme = false;
                    state->theme_mode = (theme_choice == 1) ? 1 : 0;
                    state->reader_palette_id = state->theme_mode ? 3 : 0;
                    if (state->db) {
                        mkt_settings_set(state->db, MKT_SETTINGS_KEY_THEME,
                                         state->theme_mode ? "dark" : "light");
                        mkt_settings_set(state->db, MKT_SETTINGS_KEY_FOLLOW_SYSTEM, "0");
                        char buf[16];
                        snprintf(buf, sizeof buf, "%d", state->reader_palette_id);
                        mkt_settings_set(state->db, MKT_SETTINGS_KEY_READER_PALETTE, buf);
                    }
                }
            }

            cui_gap(ui, 2);
            cui_text(ui, mkt_tr(MKT_S_SETTINGS_READER_APPEARANCE), .font = CUI_FONT_MEDIUM);
            for (size_t p = 0; p < mkt_reader_palette_count(); p++) {
                const mkt_reader_palette *pal = mkt_reader_palette_get(p);
                if (!pal) continue;
                if (pal->is_dark != (state->theme_mode == 1)) continue;
                bool selected = (pal->id == state->reader_palette_id);
                cui_push_id_int(ui, (int)pal->id);
                cui_card(ui, .gap = 4, .width = CUI_FILL, .selected = selected, .id = pal->name) {
                    cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER, .width = CUI_FILL) {
                        cui_box(ui, .width = CUI_PX(16), .height = CUI_PX(16), .radius = 4,
                                .bg = (cui_color){ (pal->reader_background >> 16) & 0xff,
                                                    (pal->reader_background >> 8) & 0xff,
                                                    pal->reader_background & 0xff, 255 }) {};
                        cui_box(ui, .width = CUI_PX(16), .height = CUI_PX(16), .radius = 4,
                                .bg = (cui_color){ (pal->paper_background >> 16) & 0xff,
                                                    (pal->paper_background >> 8) & 0xff,
                                                    pal->paper_background & 0xff, 255 }) {};
                        cui_box(ui, .width = CUI_PX(16), .height = CUI_PX(16), .radius = 4,
                                .bg = (cui_color){ (pal->accent >> 16) & 0xff,
                                                    (pal->accent >> 8) & 0xff,
                                                    pal->accent & 0xff, 255 }) {};
                        cui_text(ui, pal->name, .font = CUI_FONT_MEDIUM, .width = CUI_FILL);
                        if (selected) cui_badge(ui, mkt_tr(MKT_S_SETTINGS_SELECTED), .tone = CUI_TONE_INFO, .size = CUI_SIZE_SM);
                    }
                    cui_secondary(ui, pal->description);
                    if (cui_button(ui, mkt_tr(MKT_S_SETTINGS_USE_PALETTE), .size = CUI_SIZE_SM)) {
                        state->reader_palette_id = pal->id;
                        if (state->db) {
                            char buf[16];
                            snprintf(buf, sizeof buf, "%d", pal->id);
                            mkt_settings_set(state->db, MKT_SETTINGS_KEY_READER_PALETTE, buf);
                        }
                        set_message(state, false, mkt_tr(MKT_S_SETTINGS_READER_PALETTE_CHANGED));
                    }
                }
            }
            cui_pop_id(ui);
        }



        cui_gap(ui, 2);
        cui_separator(ui);
        cui_gap(ui, 2);
        /* Scanning */
        cui_card(ui, .gap = 6, .width = CUI_FILL) {
            cui_row(ui, .gap = 8) {
                if (cui_button(ui, mkt_tr(MKT_S_SETTINGS_RESCAN), .icon = CUI_ICON_REFRESH_CW)) {
                    start_scan(state);
                }
                if (cui_button(ui, mkt_tr(MKT_S_SETTINGS_MISSING_FILES), .icon = CUI_ICON_TRIANGLE_ALERT)) {
                    state->page = MKT_PAGE_MISSING;
                }
                if (cui_button(ui, mkt_tr(MKT_S_NAV_DUPLICATES), .icon = CUI_ICON_COPY)) {
                    state->page = MKT_PAGE_DUPLICATES;
                    duplicates_page_load(state);
                }
            }
            if (state->has_scan_report) {
                char report[256];
                snprintf(report, sizeof report, mkt_tr(MKT_S_SETTINGS_SCAN_REPORT_FMT),
                         state->scan_report.files_found, state->scan_report.books_added,
                         state->scan_report.books_updated, state->scan_report.books_missing,
                         state->scan_report.errors);
                cui_secondary(ui, report);
            }
        }

        cui_gap(ui, 2);
        cui_separator(ui);
        cui_gap(ui, 2);
        /* Data */
        cui_card(ui, .gap = 6, .width = CUI_FILL) {
            cui_text(ui, mkt_tr(MKT_S_SETTINGS_DATA_STORAGE), .font = CUI_FONT_DISPLAY);
            char data_dir[1024];
            if (mkt_data_dir(data_dir, sizeof data_dir)) cui_text(ui, data_dir, .selectable = true);
            else cui_secondary(ui, mkt_tr(MKT_S_SETTINGS_UNKNOWN));
            cui_secondary(ui, mkt_tr(MKT_S_SETTINGS_STORAGE_DESC));

            cui_gap(ui, 2);
            cui_row(ui, .gap = 8) {
                if (cui_button(ui, mkt_tr(MKT_S_SETTINGS_BACKUP_DB), .icon = CUI_ICON_SAVE)) {
                    char out[1024] = {0};
                    if (cui_app_file_dialog(NULL, &(cui_file_dialog_opts){ .kind = CUI_FILE_SAVE,
                            .title = mkt_tr(MKT_S_SETTINGS_BACKUP_TITLE), .filter_name = "Database", .filter = "db" },
                            out, sizeof out) && out[0]) {
                        FILE *src = fopen(state->db_path, "rb");
                        FILE *dst = fopen(out, "wb");
                        if (src && dst) {
                            char buf[65536];
                            size_t n;
                            while ((n = fread(buf, 1, sizeof buf, src)) > 0) fwrite(buf, 1, n, dst);
                            fclose(src); fclose(dst);
                            set_message(state, false, mkt_tr(MKT_S_SETTINGS_BACKUP_OK));
                        } else {
                            if (src) fclose(src);
                            if (dst) fclose(dst);
                            set_message(state, true, mkt_tr(MKT_S_SETTINGS_BACKUP_FAIL));
                        }
                    }
                }
                if (cui_button(ui, mkt_tr(MKT_S_SETTINGS_CLEAR_CACHE), .icon = CUI_ICON_TRASH_2)) {
                    mkt_cover_cache_clear(ui, &state->cover_cache);
                    set_message(state, false, mkt_tr(MKT_S_SETTINGS_CACHE_CLEARED));
                }
            }
        }

        if (state->message[0] != '\0') {
            if (state->message_error) cui_text(ui, state->message, .color = CUI_COLOR_DANGER);
            else cui_secondary(ui, state->message);
        }
    }
}

cui_texture mkt_ui_load_logo(cui_ctx *ui) {
    static cui_texture tex = 0;
    static int loaded = 0;
    if (loaded) return tex;
    loaded = 1;
    const char *candidates[] = { "assets/logo.png", "../assets/logo.png", "../../assets/logo.png" };
    for (size_t i = 0; i < sizeof candidates / sizeof candidates[0]; i++) {
        int w = 0, h = 0;
        tex = cui_image_load(ui, candidates[i], &w, &h);
        if (tex) break;
    }
    return tex;
}

static void about_page(cui_ctx *ui, mkt_shell_state *state) {
    (void)state;
    cui_texture logo_tex = mkt_ui_load_logo(ui);
    cui_card(ui, .gap = 10, .width = CUI_FILL) {
        if (logo_tex) cui_image(ui, logo_tex, .width = CUI_PX(64), .height = CUI_PX(64));
        cui_text(ui, "مكتبتي", .font = CUI_FONT_DISPLAY, .size = 24);
        cui_secondary(ui, "Maktabati");
        cui_gap(ui, 6);
        cui_text(ui, mkt_tr(MKT_S_ABOUT_MADE_BY), .font = CUI_FONT_MEDIUM);
        time_t now = time(NULL);
        struct tm *tm = localtime(&now);
        int year = tm ? (tm->tm_year + 1900) : 2026;
        char copyright[64];
        snprintf(copyright, sizeof copyright, "© %d Anes Diaf", year);
        cui_secondary(ui, copyright);
        cui_gap(ui, 6);
        char version_buf[64];
        snprintf(version_buf, sizeof version_buf, mkt_tr(MKT_S_ABOUT_VERSION_FMT), "0.1.0");
        cui_secondary(ui, version_buf);
        cui_secondary(ui, mkt_tr(MKT_S_ABOUT_THIRD_PARTY));
    }
}

bool mkt_shell_open_book_details(mkt_shell_state *state, long long book_id) {
    if (!state || !state->db || book_id <= 0) return false;
    mkt_book_details_free(&state->details);
    state->details_loaded = false;
    if (mkt_repo_books_get_details(state->db, book_id, &state->details) != MKT_OK) {
        set_message(state, true, mkt_tr(MKT_S_BOOK_DETAILS_LOAD_FAILED));
        return false;
    }
    state->details_loaded = true;
    mkt_reading_progress progress;
    memset(&progress, 0, sizeof progress);
    (void)mkt_repo_reading_progress_get(state->db, book_id, &progress);
    if (progress.position_kind[0]) {
        if (strcmp(progress.position_kind, "page") == 0) state->progress_kind_index = 0;
        else if (strcmp(progress.position_kind, "chapter") == 0) state->progress_kind_index = 1;
        else state->progress_kind_index = 2;
    } else {
        state->progress_kind_index = 2;
    }
    if (progress.page > 0) snprintf(state->progress_page, sizeof state->progress_page, "%d", progress.page);
    else state->progress_page[0] = '\0';
    if (progress.total_pages > 0) snprintf(state->progress_total_pages, sizeof state->progress_total_pages, "%d", progress.total_pages);
    else if (state->details.page_count > 0) snprintf(state->progress_total_pages, sizeof state->progress_total_pages, "%d", state->details.page_count);
    else state->progress_total_pages[0] = '\0';
    if (progress.percent > 0) snprintf(state->progress_percent, sizeof state->progress_percent, "%.0f", progress.percent);
    else state->progress_percent[0] = '\0';
    snprintf(state->progress_chapter, sizeof state->progress_chapter, "%s", progress.chapter);
    if (state->page != MKT_PAGE_BOOK) state->book_return_page = state->page;
    state->page = MKT_PAGE_BOOK;
    state->dialog = MKT_DIALOG_NONE;
    return true;
}

static void join_authors(const mkt_book_details *d, char *out, size_t cap) {
    if (!out || cap == 0) return;
    out[0] = '\0';
    size_t used = 0;
    for (size_t i = 0; i < d->author_count; i++) {
        if (!d->authors[i] || !d->authors[i][0]) continue;
        const char *sep = used > 0 ? ", " : "";
        int n = snprintf(out + used, cap - used, "%s%s", sep, d->authors[i]);
        if (n < 0 || (size_t)n >= cap - used) break;
        used += (size_t)n;
    }
}

static const char *title_source_label(const char *source) {
    if (source && strcmp(source, "document") == 0) return mkt_tr(MKT_S_SOURCE_DOCUMENT);
    if (source && strcmp(source, "user") == 0) return mkt_tr(MKT_S_SOURCE_USER);
    if (source && strcmp(source, "filename") == 0) return mkt_tr(MKT_S_SOURCE_FILENAME);
    return mkt_tr(MKT_S_BOOK_DETAILS_UNKNOWN);
}

/* Copy text into a fixed buffer, truncating safely. */
static void book_copy_text(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    snprintf(dst, cap, "%s", src ? src : "");
}

/* Source of one metadata field for the details view. Returns NULL when the
 * value is missing and was not edited in the app. */
static const char *metadata_field_source(const mkt_book_details *d, unsigned field,
                                         bool has_value, bool *edited_out) {
    bool edited = (d->user_fields & field) != 0;
    if (field == MKT_BOOK_FIELD_TITLE && strcmp(d->title_source, "user") == 0) edited = true;
    /* Country is never taken from document metadata; a value is user-entered. */
    if (field == MKT_BOOK_FIELD_COUNTRY && has_value) edited = true;
    if (edited_out) *edited_out = edited;
    if (edited) return has_value ? mkt_tr(MKT_S_SOURCE_USER) : mkt_tr(MKT_S_SOURCE_CLEARED);
    if (!has_value) return NULL;
    if (field == MKT_BOOK_FIELD_TITLE) return title_source_label(d->title_source);
    return mkt_tr(MKT_S_SOURCE_DOCUMENT);
}

static void detail_row(cui_ctx *ui, const char *label, const char *value) {
    cui_column(ui, .gap = 1, .width = CUI_FILL) {
        cui_muted(ui, label);
        if (value && value[0]) cui_text(ui, value, .selectable = true);
        else cui_secondary(ui, mkt_tr(MKT_S_BOOK_DETAILS_UNKNOWN));
    }
}

static void detail_row_src(cui_ctx *ui, const char *label, const char *value,
                           const char *source, bool edited) {
    cui_column(ui, .gap = 1, .width = CUI_FILL) {
        cui_row(ui, .gap = 6, .align = CUI_ALIGN_CENTER, .wrap = true) {
            cui_muted(ui, label);
            if (source) {
                cui_badge(ui, source, .tone = edited ? CUI_TONE_INFO : CUI_TONE_NEUTRAL,
                          .size = CUI_SIZE_SM);
            }
        }
        if (value && value[0]) cui_text(ui, value, .selectable = true);
        else cui_secondary(ui, mkt_tr(MKT_S_BOOK_DETAILS_UNKNOWN));
    }
}

static void detail_meta_row(cui_ctx *ui, const mkt_book_details *d, unsigned field,
                            const char *label, const char *value) {
    bool has_value = value && value[0];
    bool edited = false;
    const char *source = metadata_field_source(d, field, has_value, &edited);
    detail_row_src(ui, label, value, source, edited);
}

bool mkt_shell_open_metadata_edit(mkt_shell_state *state) {
    if (!state || !state->details_loaded) return false;
    const mkt_book_details *d = &state->details;
    book_copy_text(state->edit_title, sizeof state->edit_title, d->title);
    join_authors(d, state->edit_authors, sizeof state->edit_authors);
    book_copy_text(state->edit_publisher, sizeof state->edit_publisher, d->publisher);
    if (d->pub_year > 0) snprintf(state->edit_year, sizeof state->edit_year, "%d", d->pub_year);
    else state->edit_year[0] = '\0';
    book_copy_text(state->edit_country, sizeof state->edit_country, d->country);
    book_copy_text(state->edit_language, sizeof state->edit_language, d->language);
    book_copy_text(state->edit_identifiers, sizeof state->edit_identifiers, d->identifiers);
    book_copy_text(state->edit_description, sizeof state->edit_description, d->description);
    state->dialog_error[0] = '\0';
    state->edit_active_field = -1;
    state->dialog = MKT_DIALOG_EDIT_METADATA;
    return true;
}

/* Empty means no year; otherwise digits only in 1..9999. */
static bool parse_year_field(const char *text, int *year_out) {
    const char *p = text ? text : "";
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p == '\0') {
        *year_out = 0;
        return true;
    }
    int value = 0;
    int digits = 0;
    while (*p >= '0' && *p <= '9') {
        if (digits >= 4) return false;
        value = value * 10 + (*p - '0');
        digits++;
        p++;
    }
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != '\0' || digits == 0 || value < 1 || value > 9999) return false;
    *year_out = value;
    return true;
}

bool mkt_shell_save_metadata_edit(mkt_shell_state *state) {
    if (!state || !state->db || !state->details_loaded) return false;
    int year = 0;
    if (!parse_year_field(state->edit_year, &year)) {
        snprintf(state->dialog_error, sizeof state->dialog_error, "%s",
                 mkt_tr(MKT_S_METADATA_ERR_YEAR));
        return false;
    }
    mkt_book_metadata_edit edit;
    memset(&edit, 0, sizeof edit);
    edit.title = state->edit_title;
    edit.authors = state->edit_authors;
    edit.publisher = state->edit_publisher;
    edit.pub_year = year;
    edit.country = state->edit_country;
    edit.language = state->edit_language;
    edit.identifiers = state->edit_identifiers;
    edit.description = state->edit_description;

    long long id = state->details.id;
    mkt_error err = mkt_repo_books_update_app_metadata(state->db, id, &edit);
    if (err != MKT_OK) {
        snprintf(state->dialog_error, sizeof state->dialog_error, "%s",
                 mkt_tr(err == MKT_ERR_NOT_FOUND ? MKT_S_METADATA_ERR_GONE
                                                 : MKT_S_METADATA_ERR_SAVE));
        return false;
    }
    state->dialog_error[0] = '\0';
    state->edit_active_field = -1;
    mkt_shell_refresh_library(state);
    if (!mkt_shell_open_book_details(state, id)) {
        state->dialog = MKT_DIALOG_NONE;
        set_message(state, true, mkt_tr(MKT_S_BOOK_DETAILS_LOAD_FAILED));
        return false;
    }
    set_message(state, false, mkt_tr(MKT_S_METADATA_SAVED));
    return true;
}

static void book_page(cui_ctx *ui, mkt_shell_state *state) {
    if (!state->details_loaded) {
        state->page = state->book_return_page ? state->book_return_page : MKT_PAGE_LIBRARY;
        return;
    }
    mkt_book_details *d = &state->details;
    const char *display_title = d->title[0] ? d->title : d->filename;
    char authors[700];
    join_authors(d, authors, sizeof authors);
    char year[24];
    year[0] = '\0';
    if (d->pub_year > 0) snprintf(year, sizeof year, "%d", d->pub_year);
    const char *category_name = mkt_tr(MKT_S_CATEGORIES_UNCATEGORIZED);
    for (size_t i = 0; i < state->cats.count; i++) {
        if (state->cats.items[i].id == d->category_id) {
            category_name = state->cats.items[i].rel_path;
            break;
        }
    }
    cui_texture cover = mkt_cover_cache_get(ui, &state->cover_cache, d->id, d->cover_path);
        (void)display_title;
    cui_heading(ui, display_title, 2);
    if (authors[0]) cui_secondary(ui, authors);
    cui_row(ui, .gap = 8, .align = CUI_ALIGN_END, .width = CUI_FILL) {
        if (cui_button(ui, mkt_tr(MKT_S_BACK), .icon = CUI_ICON_ARROW_LEFT, .size = CUI_SIZE_SM)) {
            state->page = state->book_return_page ? state->book_return_page : MKT_PAGE_LIBRARY;
        }
        if (cui_button(ui, mkt_tr(MKT_S_BOOK_DETAILS_EDIT), .icon = CUI_ICON_PENCIL,
                       .size = CUI_SIZE_SM, .variant = CUI_BUTTON_PRIMARY)) {
            (void)mkt_shell_open_metadata_edit(state);
        }
        if (cui_button(ui, mkt_tr(MKT_S_OPEN_DOCUMENT), .icon = CUI_ICON_EXTERNAL_LINK,
                       .size = CUI_SIZE_SM)) {
            char full[2200];
            if (!book_full_path(state, d->rel_path, full, sizeof full) ||
                !mkt_platform_open_path(full)) {
                char line[400];
                snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_OPEN_FAILED_FMT), d->filename);
                set_message(state, true, line);
            }
        }
        cui_spacer(ui);
        {
            int cur = MKT_READING_STATUS_UNSET;
            (void)mkt_repo_reading_status_get(state->db, d->id, &cur);
            const char *status_items[MKT_READING_STATUS_COUNT];
            for (int s = MKT_READING_STATUS_UNSET; s < MKT_READING_STATUS_COUNT; s++)
                status_items[s] = reading_status_filter_label(s);
            int sel = cur;
            cui_column(ui, .gap = 2, .align = CUI_ALIGN_END) {
                cui_label(ui, mkt_tr(MKT_S_BOOK_DETAILS_STATUS));
                if (cui_select(ui, "details-reading-status", status_items,
                               MKT_READING_STATUS_COUNT, &sel, .width = CUI_PX(220))) {
                    (void)mkt_repo_reading_status_set(state->db, d->id, sel);
                }
            }
        }
    }
        if (state->message[0] != '\0') {
            if (state->message_error) {
                cui_text(ui, state->message, .color = CUI_COLOR_DANGER);
            } else {
                cui_secondary(ui, state->message);
            }
        }
        cui_separator(ui);
        cui_scroll(ui, .id = "book-details-scroll", .width = CUI_FILL, .height = CUI_FILL) {
            cui_column(ui, .gap = 16, .width = CUI_FILL) {
                cui_text(ui, mkt_tr(MKT_S_BOOK_DETAILS_SOURCE_NOTE), .size = 12.5f,
                         .color = CUI_COLOR_TEXT_SECONDARY);
                cui_row(ui, .gap = 20, .align = CUI_ALIGN_START, .wrap = true) {
                    mkt_book_card_cover(ui, cover, 180, 270);
                    cui_column(ui, .gap = 10, .width = CUI_FILL, .min_width = 380) {
                        detail_meta_row(ui, d, MKT_BOOK_FIELD_TITLE,
                                        mkt_tr(MKT_S_BOOK_DETAILS_TITLE_LABEL), d->title);
                        detail_meta_row(ui, d, MKT_BOOK_FIELD_AUTHORS,
                                        mkt_tr(MKT_S_BOOK_DETAILS_AUTHORS), authors);
                        detail_meta_row(ui, d, MKT_BOOK_FIELD_PUBLISHER,
                                        mkt_tr(MKT_S_BOOK_DETAILS_PUBLISHER), d->publisher);
                        detail_meta_row(ui, d, MKT_BOOK_FIELD_YEAR,
                                        mkt_tr(MKT_S_BOOK_DETAILS_YEAR), year);
                        detail_meta_row(ui, d, MKT_BOOK_FIELD_COUNTRY,
                                        mkt_tr(MKT_S_BOOK_DETAILS_COUNTRY), d->country);
                        detail_meta_row(ui, d, MKT_BOOK_FIELD_LANGUAGE,
                                        mkt_tr(MKT_S_BOOK_DETAILS_LANGUAGE), d->language);
                        detail_meta_row(ui, d, MKT_BOOK_FIELD_IDENTIFIERS,
                                        mkt_tr(MKT_S_BOOK_DETAILS_IDENTIFIERS), d->identifiers);
                        detail_row(ui, mkt_tr(MKT_S_BOOK_DETAILS_FORMAT),
                                   format_label(format_index(d->format)));
                        detail_row(ui, mkt_tr(MKT_S_BOOK_DETAILS_CATEGORY), category_name);
                        detail_row(ui, mkt_tr(MKT_S_BOOK_DETAILS_FILE), d->filename);
                        detail_row(ui, mkt_tr(MKT_S_BOOK_DETAILS_LOCATION), d->rel_path);
                        detail_row(ui, mkt_tr(MKT_S_BOOK_DETAILS_COVER),
                                   cover_kind_label(d->cover_kind));
                        detail_row(ui, mkt_tr(MKT_S_BOOK_DETAILS_STATUS),
                                   mkt_tr(d->missing ? MKT_S_BOOK_DETAILS_STATUS_MISSING
                                                     : MKT_S_BOOK_DETAILS_STATUS_AVAILABLE));
                        if (d->page_count > 0) {
                            char pc[32];
                            snprintf(pc, sizeof pc, "%d", d->page_count);
                            detail_row(ui, mkt_tr(MKT_S_BOOK_PAGE_PAGES), pc);
                        }
                    }
                }
                cui_separator(ui);
                detail_meta_row(ui, d, MKT_BOOK_FIELD_DESCRIPTION,
                                mkt_tr(MKT_S_BOOK_DETAILS_DESCRIPTION), d->description);
                cui_separator(ui);
        cui_separator(ui);

        /* Reading progress. */
        {
            mkt_reading_progress progress;
            memset(&progress, 0, sizeof progress);
            (void)mkt_repo_reading_progress_get(state->db, d->id, &progress);
            cui_label(ui, mkt_tr(MKT_S_PROGRESS_TITLE));
            if (progress.has_row) {
                char summary[256];
                summary[0] = '\0';
                if (strcmp(progress.position_kind, "page") == 0 && progress.page > 0) {
                    if (progress.total_pages > 0)
                        snprintf(summary, sizeof summary, mkt_tr(MKT_S_BOOK_PAGE_PAGE_OF_FMT), progress.page, progress.total_pages);
                    else
                        snprintf(summary, sizeof summary, mkt_tr(MKT_S_BOOK_PAGE_PAGE_FMT), progress.page);
                } else if (strcmp(progress.position_kind, "chapter") == 0 && progress.chapter[0]) {
                    snprintf(summary, sizeof summary, mkt_tr(MKT_S_BOOK_PAGE_CHAPTER_FMT), progress.chapter);
                } else if (progress.percent > 0) {
                    snprintf(summary, sizeof summary, "%.0f%%", progress.percent);
                } else {
                    snprintf(summary, sizeof summary, "%s", mkt_tr(MKT_S_PROGRESS_NONE));
                }
                cui_secondary(ui, summary);
                if (progress.last_read_at[0]) {
                    char line[128];
                    snprintf(line, sizeof line, mkt_tr(MKT_S_LAST_READ_FMT), progress.last_read_at);
                    cui_secondary(ui, line);
                }
            } else {
                cui_secondary(ui, mkt_tr(MKT_S_PROGRESS_NONE));
            }

            const char *kind_items[3] = { mkt_tr(MKT_S_BOOK_PAGE_PAGE), mkt_tr(MKT_S_BOOK_PAGE_CHAPTER), mkt_tr(MKT_S_BOOK_PAGE_PERCENT) };
            (void)cui_select(ui, "details-progress-kind", kind_items, 3,
                             &state->progress_kind_index, .label = mkt_tr(MKT_S_PROGRESS_KIND),
                             .width = CUI_PX(180));

            if (state->progress_kind_index == 0) {
                cui_input(ui, "details-progress-page", state->progress_page,
                          sizeof state->progress_page, .label = mkt_tr(MKT_S_PROGRESS_PAGE),
                          .width = CUI_PX(120));
                cui_input(ui, "details-progress-total", state->progress_total_pages,
                          sizeof state->progress_total_pages,
                          .label = mkt_tr(MKT_S_PROGRESS_TOTAL_PAGES), .width = CUI_PX(120));
            } else if (state->progress_kind_index == 1) {
                cui_input(ui, "details-progress-chapter", state->progress_chapter,
                          sizeof state->progress_chapter,
                          .label = mkt_tr(MKT_S_PROGRESS_CHAPTER), .width = CUI_FILL);
            } else {
                cui_input(ui, "details-progress-percent", state->progress_percent,
                          sizeof state->progress_percent,
                          .label = mkt_tr(MKT_S_PROGRESS_PERCENT), .width = CUI_PX(120));
            }

            /* Show the calculated details when a page count is available. */
            if (state->progress_kind_index == 0) {
                int page = atoi(state->progress_page);
                int total = atoi(state->progress_total_pages);
                if (total <= 0) total = d->page_count;
                if (total > 0 && page > 0) {
                    if (page > total) page = total;
                    int remaining = total - page;
                    if (remaining < 0) remaining = 0;
                    double pct = (double)page * 100.0 / (double)total;
                    char line[128];
                    snprintf(line, sizeof line, mkt_tr(MKT_S_PROGRESS_DETAIL_PAGE_FMT),
                             pct, page, total, remaining);
                    cui_secondary(ui, line);
                }
            } else if (state->progress_kind_index == 2 && d->page_count > 0) {
                double pct = atof(state->progress_percent);
                if (pct < 0) pct = 0;
                if (pct > 100) pct = 100;
                int read = (int)(pct / 100.0 * (double)d->page_count + 0.5);
                if (read > d->page_count) read = d->page_count;
                int remaining = d->page_count - read;
                if (remaining < 0) remaining = 0;
                char line[128];
                snprintf(line, sizeof line, mkt_tr(MKT_S_PROGRESS_DETAIL_PERCENT_FMT),
                         read, d->page_count, remaining);
                cui_secondary(ui, line);
            }

            cui_row(ui, .gap = 8, .align = CUI_ALIGN_END) {
                if (cui_button(ui, mkt_tr(MKT_S_PROGRESS_SAVE), .variant = CUI_BUTTON_PRIMARY)) {
                    mkt_reading_progress p;
                    memset(&p, 0, sizeof p);
                    p.status = MKT_READING_STATUS_ANY;
                    if (state->progress_kind_index == 0) {
                        snprintf(p.position_kind, sizeof p.position_kind, "page");
                        p.page = atoi(state->progress_page);
                        p.total_pages = atoi(state->progress_total_pages);
                        if (p.page < 0) p.page = 0;
                        if (p.total_pages < 0) p.total_pages = 0;
                        if (p.total_pages > 0 && p.page > p.total_pages) p.page = p.total_pages;
                        if (p.total_pages <= 0 && d->page_count > 0) p.total_pages = d->page_count;
                        if (p.total_pages > 0 && p.page > 0) {
                            p.percent = (double)p.page * 100.0 / (double)p.total_pages;
                            if (p.percent > 100.0) p.percent = 100.0;
                        } else {
                            p.percent = 0;
                        }
                    } else if (state->progress_kind_index == 1) {
                        snprintf(p.position_kind, sizeof p.position_kind, "chapter");
                        snprintf(p.chapter, sizeof p.chapter, "%s", state->progress_chapter);
                    } else {
                        snprintf(p.position_kind, sizeof p.position_kind, "percent");
                        p.percent = atof(state->progress_percent);
                        if (p.percent < 0) p.percent = 0;
                        if (p.percent > 100) p.percent = 100;
                    }
                    (void)mkt_repo_reading_progress_update(state->db, d->id, &p);
                }
                if (cui_button(ui, mkt_tr(MKT_S_PROGRESS_MARK_COMPLETE))) {
                    (void)mkt_repo_reading_progress_mark_complete(state->db, d->id);
                }
            }
        }

        cui_separator(ui);

        /* Notes for this book. */
        {
            mkt_note_list notes;
            memset(&notes, 0, sizeof notes);
            (void)mkt_repo_notes_list(state->db, d->id, &notes);
            cui_label(ui, mkt_tr(MKT_S_NOTES));
            if (notes.count == 0) {
                cui_secondary(ui, mkt_tr(MKT_S_NOTES_EMPTY));
            }
            for (size_t i = 0; i < notes.count; i++) {
                mkt_note *n = &notes.items[i];
                cui_card(ui, .gap = 4, .pad = 8) {
                    if (n->title[0]) cui_text(ui, n->title, .font = CUI_FONT_MEDIUM, .size = 13.0f);
                    if (n->body[0]) cui_text(ui, n->body, .size = 12.5f);
                    char meta[256];
                    meta[0] = '\0';
                    if (n->page > 0) {
                        char p[32];
                        snprintf(p, sizeof p, "p.%d", n->page);
                        /* append */
                        if (meta[0]) strncat(meta, "  ", sizeof meta - strlen(meta) - 1);
                        strncat(meta, p, sizeof meta - strlen(meta) - 1);
                    }
                    if (n->chapter[0]) {
                        if (meta[0]) strncat(meta, "  ", sizeof meta - strlen(meta) - 1);
                        strncat(meta, n->chapter, sizeof meta - strlen(meta) - 1);
                    }
                    if (n->position_label[0]) {
                        if (meta[0]) strncat(meta, "  ", sizeof meta - strlen(meta) - 1);
                        strncat(meta, n->position_label, sizeof meta - strlen(meta) - 1);
                    }
                    if (meta[0]) cui_secondary(ui, meta);
                    if (n->updated_at[0]) {
                        char line[96];
                        snprintf(line, sizeof line, mkt_tr(MKT_S_BOOK_PAGE_UPDATED_FMT), n->updated_at);
                        cui_muted(ui, line);
                    }
                    cui_row(ui, .gap = 6) {
                        if (cui_button(ui, mkt_tr(MKT_S_EDIT), .size = CUI_SIZE_SM)) {
                            state->note_edit_id = n->id;
                            snprintf(state->note_edit_title, sizeof state->note_edit_title, "%s", n->title);
                            snprintf(state->note_edit_body, sizeof state->note_edit_body, "%s", n->body);
                            if (n->page > 0) snprintf(state->note_edit_page, sizeof state->note_edit_page, "%d", n->page);
                            else state->note_edit_page[0] = '\0';
                            snprintf(state->note_edit_chapter, sizeof state->note_edit_chapter, "%s", n->chapter);
                            snprintf(state->note_edit_position, sizeof state->note_edit_position, "%s", n->position_label);
                            state->dialog = MKT_DIALOG_NOTE_EDIT;
                        }
                        if (cui_button(ui, "Delete", .size = CUI_SIZE_SM, .variant = CUI_BUTTON_OUTLINE)) {
                            (void)mkt_repo_notes_delete(state->db, n->id);
                        }
                    }
                }
            }
            mkt_note_list_free(&notes);
            if (cui_button(ui, mkt_tr(MKT_S_NOTES_ADD), .icon = CUI_ICON_PLUS, .size = CUI_SIZE_SM,
                           .variant = CUI_BUTTON_PRIMARY)) {
                state->note_edit_id = 0;
                state->note_edit_title[0] = '\0';
                state->note_edit_body[0] = '\0';
                state->note_edit_page[0] = '\0';
                state->note_edit_chapter[0] = '\0';
                state->note_edit_position[0] = '\0';
                state->dialog = MKT_DIALOG_NOTE_EDIT;
            }
        }

        /* Tags assigned to this book. */
        {
            mkt_tag_list book_tags;
            memset(&book_tags, 0, sizeof book_tags);
            (void)mkt_repo_tags_for_book(state->db, d->id, &book_tags);
            cui_label(ui, mkt_tr(MKT_S_FILTER_TAG));
            cui_row(ui, .gap = 6, .wrap = true) {
                for (size_t i = 0; i < book_tags.count; i++) {
                    char lbl[300];
                    snprintf(lbl, sizeof lbl, "%s  x", book_tags.items[i].name);
                    if (cui_button(ui, lbl, .size = CUI_SIZE_SM,
                                   .variant = CUI_BUTTON_OUTLINE)) {
                        (void)mkt_repo_tags_unassign(state->db, d->id, book_tags.items[i].id);
                    }
                }
                mkt_tag_list_free(&book_tags);
            }
            /* Add a tag. */
            if (state->tags.count > 0) {
                static int add_idx = 0;
                if (add_idx < 0 || (size_t)add_idx >= state->tags.count) add_idx = 0;
                const char **items = malloc(state->tags.count * sizeof *items);
                if (items) {
                    for (size_t i = 0; i < state->tags.count; i++) items[i] = state->tags.items[i].name;
                    cui_row(ui, .gap = 8, .align = CUI_ALIGN_END) {
                        if (cui_select(ui, "details-tag-add", items, (int)state->tags.count,
                                       &add_idx, .width = CUI_PX(180))) { /* noop */ }
                        if (cui_button(ui, mkt_tr(MKT_S_TAGS_ASSIGN), .size = CUI_SIZE_SM,
                                       .variant = CUI_BUTTON_PRIMARY)) {
                            (void)mkt_repo_tags_assign(state->db, d->id,
                                                       state->tags.items[add_idx].id);
                        }
                    }
                    free(items);
                }
            }
        }

        cui_separator(ui);

        /* Collections assigned to this book. */
        {
            mkt_collection_list book_colls;
            memset(&book_colls, 0, sizeof book_colls);
            (void)mkt_repo_collections_for_book(state->db, d->id, &book_colls);
            cui_label(ui, mkt_tr(MKT_S_NAV_COLLECTIONS));
            cui_row(ui, .gap = 6, .wrap = true) {
                for (size_t i = 0; i < book_colls.count; i++) {
                    char lbl[300];
                    snprintf(lbl, sizeof lbl, "%s  x", book_colls.items[i].name);
                    if (cui_button(ui, lbl, .size = CUI_SIZE_SM,
                                   .variant = CUI_BUTTON_OUTLINE)) {
                        (void)mkt_repo_collections_unassign(state->db, d->id, book_colls.items[i].id);
                    }
                }
                mkt_collection_list_free(&book_colls);
            }
            if (state->collections.count > 0) {
                static int add_idx = 0;
                if (add_idx < 0 || (size_t)add_idx >= state->collections.count) add_idx = 0;
                const char **items = malloc(state->collections.count * sizeof *items);
                if (items) {
                    for (size_t i = 0; i < state->collections.count; i++) items[i] = state->collections.items[i].name;
                    cui_row(ui, .gap = 8, .align = CUI_ALIGN_END) {
                        if (cui_select(ui, "details-collection-add", items, (int)state->collections.count,
                                       &add_idx, .width = CUI_PX(180))) { /* noop */ }
                        if (cui_button(ui, mkt_tr(MKT_S_COLLECTIONS_ASSIGN), .size = CUI_SIZE_SM,
                                       .variant = CUI_BUTTON_PRIMARY)) {
                            (void)mkt_repo_collections_assign(state->db, d->id,
                                                           state->collections.items[add_idx].id);
                        }
                    }
                    free(items);
                }
            }
        }

        cui_separator(ui);

        cui_separator(ui);

        /* Reading lists assigned to this book. */
        {
            mkt_reading_list_list book_lists;
            memset(&book_lists, 0, sizeof book_lists);
            (void)mkt_repo_reading_lists_for_book(state->db, d->id, &book_lists);
            cui_label(ui, mkt_tr(MKT_S_NAV_READING_LIST));
            cui_row(ui, .gap = 6, .wrap = true) {
                for (size_t i = 0; i < book_lists.count; i++) {
                    char lbl[300];
                    snprintf(lbl, sizeof lbl, "%s  x", book_lists.items[i].name);
                    if (cui_button(ui, lbl, .size = CUI_SIZE_SM,
                                   .variant = CUI_BUTTON_OUTLINE)) {
                        (void)mkt_repo_reading_lists_unassign(state->db, d->id, book_lists.items[i].id);
                    }
                }
                mkt_reading_list_list_free(&book_lists);
            }
            if (state->reading_lists.count > 0) {
                static int add_idx = 0;
                if (add_idx < 0 || (size_t)add_idx >= state->reading_lists.count) add_idx = 0;
                const char **items = malloc(state->reading_lists.count * sizeof *items);
                if (items) {
                    for (size_t i = 0; i < state->reading_lists.count; i++) items[i] = state->reading_lists.items[i].name;
                    cui_row(ui, .gap = 8, .align = CUI_ALIGN_END) {
                        if (cui_select(ui, "details-reading-list-add", items, (int)state->reading_lists.count,
                                       &add_idx, .width = CUI_PX(180))) { /* noop */ }
                        if (cui_button(ui, mkt_tr(MKT_S_READING_LISTS_ASSIGN), .size = CUI_SIZE_SM,
                                       .variant = CUI_BUTTON_PRIMARY)) {
                            (void)mkt_repo_reading_lists_assign(state->db, d->id,
                                                               state->reading_lists.items[add_idx].id, 0, 0);
                        }
                    }
                    free(items);
                }
            }
        }

        }

    }
}

/* CUI v1.6.0 shapes static text only; text fields deliberately draw unshaped
 * text while editing (docs/integration.md, "Optional Arabic-script text
 * shaping"). Use CUI's documented static shaping for right-to-left values:
 * show a shaped value until the user chooses to edit that field, then show a
 * live shaped preview under the text field while typing. */
enum {
    MKT_META_TITLE = 0,
    MKT_META_AUTHORS,
    MKT_META_PUBLISHER,
    MKT_META_YEAR,
    MKT_META_COUNTRY,
    MKT_META_LANGUAGE,
    MKT_META_IDENTIFIERS,
    MKT_META_DESCRIPTION
};

static uint32_t metadata_next_cp(const char *s, size_t *at) {
    unsigned char c = (unsigned char)s[*at];
    if (c < 0x80) {
        (*at)++;
        return c;
    }
    if ((c & 0xE0) == 0xC0 && s[*at + 1] &&
        ((unsigned char)s[*at + 1] & 0xC0) == 0x80) {
        uint32_t cp = ((uint32_t)(c & 0x1F) << 6) |
                      ((unsigned char)s[*at + 1] & 0x3F);
        *at += 2;
        return cp;
    }
    if ((c & 0xF0) == 0xE0 && s[*at + 1] && s[*at + 2] &&
        ((unsigned char)s[*at + 1] & 0xC0) == 0x80 &&
        ((unsigned char)s[*at + 2] & 0xC0) == 0x80) {
        uint32_t cp = ((uint32_t)(c & 0x0F) << 12) |
                      (((unsigned char)s[*at + 1] & 0x3F) << 6) |
                      ((unsigned char)s[*at + 2] & 0x3F);
        *at += 3;
        return cp;
    }
    if ((c & 0xF8) == 0xF0 && s[*at + 1] && s[*at + 2] && s[*at + 3] &&
        ((unsigned char)s[*at + 1] & 0xC0) == 0x80 &&
        ((unsigned char)s[*at + 2] & 0xC0) == 0x80 &&
        ((unsigned char)s[*at + 3] & 0xC0) == 0x80) {
        uint32_t cp = ((uint32_t)(c & 0x07) << 18) |
                      (((unsigned char)s[*at + 1] & 0x3F) << 12) |
                      (((unsigned char)s[*at + 2] & 0x3F) << 6) |
                      ((unsigned char)s[*at + 3] & 0x3F);
        *at += 4;
        return cp;
    }
    (*at)++;
    return 0xFFFDu;
}

static bool metadata_is_rtl(uint32_t cp) {
    return (cp >= 0x0590 && cp <= 0x08FF) ||
           (cp >= 0xFB1D && cp <= 0xFDFF) ||
           (cp >= 0xFE70 && cp <= 0xFEFF) ||
           (cp >= 0x10800 && cp <= 0x10FFF) ||
           (cp >= 0x1E800 && cp <= 0x1EFFF);
}

static bool metadata_is_ltr(uint32_t cp) {
    if (cp < 0x80) return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z');
    return (cp >= 0x00C0 && cp <= 0x02FF) ||
           (cp >= 0x0370 && cp <= 0x058F) ||
           (cp >= 0x0900 && cp <= 0x1FFF) ||
           (cp >= 0x2C00 && cp <= 0xD7FF);
}

static bool metadata_has_rtl(const char *text) {
    if (!text) return false;
    for (size_t at = 0; text[at];) {
        if (metadata_is_rtl(metadata_next_cp(text, &at))) return true;
    }
    return false;
}

/* First-strong direction, matching CUI_DIRECTION_AUTO. */
static cui_direction metadata_text_direction(const char *text) {
    if (!text) return CUI_DIRECTION_LTR;
    for (size_t at = 0; text[at];) {
        uint32_t cp = metadata_next_cp(text, &at);
        if (metadata_is_rtl(cp)) return CUI_DIRECTION_RTL;
        if (metadata_is_ltr(cp)) return CUI_DIRECTION_LTR;
    }
    return CUI_DIRECTION_LTR;
}

static void metadata_shaped_preview(cui_ctx *ui, const char *text, bool multiline) {
    cui_column(ui, .gap = 4, .width = CUI_FILL) {
        cui_text(ui, mkt_tr(MKT_S_METADATA_SHAPED_PREVIEW), .size = 12,
                 .color = CUI_COLOR_TEXT_SECONDARY);
        cui_card(ui, .muted = true, .pad_x = 12, .pad_y = 8, .width = CUI_FILL) {
            cui_text(ui, text, .direction = metadata_text_direction(text),
                     .width = CUI_FILL, .nowrap = !multiline);
        }
    }
}

static void metadata_field(cui_ctx *ui, mkt_shell_state *state, int index,
                           const char *id, const char *label, const char *hint,
                           const char *placeholder, char *buf, size_t cap, bool multiline) {
    if (state->edit_active_field == index) {
        /* A new id per activation gives the text field fresh state, so
         * autofocus works when a shaped value is clicked again. */
        char active_id[64];
        snprintf(active_id, sizeof active_id, "%s-%u", id, state->edit_generation);
        int flags = 0;
        cui_column(ui, .gap = 6, .width = CUI_FILL) {
            if (multiline) {
                flags = cui_textarea(ui, active_id, buf, cap,
                                     .label = label, .placeholder = placeholder, .hint = hint,
                                     .height = 110, .autofocus = true);
            } else {
                flags = cui_input(ui, active_id, buf, cap,
                                  .label = label, .placeholder = placeholder, .hint = hint,
                                  .autofocus = true);
            }
            if (flags & CUI_BLURRED) state->edit_active_field = -1;
            if (metadata_has_rtl(buf)) metadata_shaped_preview(ui, buf, multiline);
        }
        return;
    }

    if (!metadata_has_rtl(buf)) {
        if (multiline) {
            (void)cui_textarea(ui, id, buf, cap, .label = label, .placeholder = placeholder,
                               .hint = hint, .height = 110);
        } else {
            (void)cui_input(ui, id, buf, cap, .label = label, .placeholder = placeholder,
                            .hint = hint);
        }
        return;
    }

    /* Shaped static display for a right-to-left value. Clicking the value (or
     * its Edit button, or Enter/Space when focused) opens the text field. */
    char card_id[64];
    snprintf(card_id, sizeof card_id, "%s-view", id);
    bool activate = false;
    cui_column(ui, .gap = 6, .width = CUI_FILL) {
        if (label && *label) {
            cui_text(ui, label, .font = CUI_FONT_MEDIUM, .line_height = 1.35f);
        }
        cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER, .width = CUI_FILL) {
            cui_card_opts card = { .id = card_id, .hoverable = true, .pad_x = 12,
                                   .pad_y = 8, .gap = 4, .width = CUI_FILL };
            if (cui_card_begin(ui, &card)) activate = true;
            cui_text(ui, buf, .direction = metadata_text_direction(buf),
                     .width = CUI_FILL, .nowrap = !multiline);
            cui_card_end(ui);
            if (cui_icon_button(ui, CUI_ICON_PENCIL, .size = CUI_SIZE_SM,
                                .variant = CUI_BUTTON_GHOST,
                                .tooltip = mkt_tr(MKT_S_METADATA_EDIT_VALUE))) {
                activate = true;
            }
        }
        if (hint && *hint) {
            cui_text(ui, hint, .size = 12, .color = CUI_COLOR_TEXT_SECONDARY,
                     .line_height = 1.4f);
        }
    }
    if (activate) {
        state->edit_active_field = index;
        state->edit_generation++;
    }
}

static void metadata_edit_dialog(cui_ctx *ui, mkt_shell_state *state) {
    bool open = true;
    cui_dialog(ui, mkt_tr(MKT_S_METADATA_EDIT_TITLE), &open,
               .description = mkt_tr(MKT_S_METADATA_EDIT_DESC),
               .width = 620, .draggable = true, .resizable = true) {
        cui_scroll(ui, .id = "book-metadata-scroll", .width = CUI_FILL, .height = CUI_PX(400)) {
            cui_column(ui, .gap = 10, .width = CUI_FILL) {
                if (state->dialog_error[0]) {
                    cui_text(ui, state->dialog_error, .color = CUI_COLOR_DANGER);
                }
                metadata_field(ui, state, MKT_META_TITLE, "meta-title",
                               mkt_tr(MKT_S_METADATA_FIELD_TITLE), NULL,
                               mkt_tr(MKT_S_METADATA_TITLE_PLACEHOLDER),
                               state->edit_title, sizeof state->edit_title, false);
                metadata_field(ui, state, MKT_META_AUTHORS, "meta-authors",
                               mkt_tr(MKT_S_METADATA_FIELD_AUTHORS),
                               mkt_tr(MKT_S_METADATA_AUTHORS_HINT), NULL,
                               state->edit_authors, sizeof state->edit_authors, false);
                metadata_field(ui, state, MKT_META_PUBLISHER, "meta-publisher",
                               mkt_tr(MKT_S_METADATA_FIELD_PUBLISHER),
                               mkt_tr(MKT_S_METADATA_PUBLISHER_HINT), NULL,
                               state->edit_publisher, sizeof state->edit_publisher, false);
                metadata_field(ui, state, MKT_META_YEAR, "meta-year",
                               mkt_tr(MKT_S_METADATA_FIELD_YEAR), NULL,
                               mkt_tr(MKT_S_METADATA_YEAR_PLACEHOLDER),
                               state->edit_year, sizeof state->edit_year, false);
                metadata_field(ui, state, MKT_META_COUNTRY, "meta-country",
                               mkt_tr(MKT_S_METADATA_FIELD_COUNTRY), NULL, NULL,
                               state->edit_country, sizeof state->edit_country, false);
                metadata_field(ui, state, MKT_META_LANGUAGE, "meta-language",
                               mkt_tr(MKT_S_METADATA_FIELD_LANGUAGE), NULL, NULL,
                               state->edit_language, sizeof state->edit_language, false);
                metadata_field(ui, state, MKT_META_IDENTIFIERS, "meta-identifiers",
                               mkt_tr(MKT_S_METADATA_FIELD_IDENTIFIERS), NULL, NULL,
                               state->edit_identifiers, sizeof state->edit_identifiers, false);
                metadata_field(ui, state, MKT_META_DESCRIPTION, "meta-description",
                               mkt_tr(MKT_S_METADATA_FIELD_DESCRIPTION), NULL, NULL,
                               state->edit_description, sizeof state->edit_description, true);
            }
        }
        cui_dialog_footer(ui) {
            if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) {
                state->dialog_error[0] = '\0';
                state->edit_active_field = -1;
                state->dialog = MKT_DIALOG_NONE;
                state->page = MKT_PAGE_BOOK;
            }
            if (cui_button(ui, mkt_tr(MKT_S_METADATA_SAVE), .variant = CUI_BUTTON_PRIMARY)) {
                (void)mkt_shell_save_metadata_edit(state);
            }
        }
    }
    if (!open && state->dialog == MKT_DIALOG_EDIT_METADATA) {
        state->dialog_error[0] = '\0';
        state->edit_active_field = -1;
        state->dialog = MKT_DIALOG_NONE;
        state->page = MKT_PAGE_BOOK;
    }
}

static void first_run_dialog(cui_ctx *ui, mkt_shell_state *state) {
    bool open = (state->dialog == MKT_DIALOG_FIRST_RUN);
    cui_dialog(ui, "Welcome", &open, .description = "Choose your language and theme.") {
        const char *lang_items[2] = { "English", "Arabic" };
        cui_select(ui, "first-run-lang", lang_items, 2, &state->first_run_lang, .label = "Language", .width = CUI_FILL);
        const char *theme_items[2] = { "Light", "Dark" };
        cui_select(ui, "first-run-theme", theme_items, 2, &state->first_run_theme, .label = "Theme", .width = CUI_FILL);
        cui_row(ui, .gap = 8, .align = CUI_ALIGN_END, .width = CUI_FILL) {
            if (cui_button(ui, "OK", .variant = CUI_BUTTON_PRIMARY)) {
                state->ui_language = state->first_run_lang;
                state->theme_mode = state->first_run_theme;
                state->reader_palette_id = state->theme_mode ? 3 : 0;
                if (state->db) {
                    mkt_settings_set(state->db, MKT_SETTINGS_KEY_UI_LANGUAGE, state->ui_language ? "ar" : "en");
                    mkt_settings_set(state->db, MKT_SETTINGS_KEY_THEME, state->theme_mode ? "dark" : "light");
                }
                state->dialog = MKT_DIALOG_NONE;
            }
            if (cui_button(ui, "Cancel")) {
                state->dialog = MKT_DIALOG_NONE;
            }
        }
    }
    if (!open && state->dialog == MKT_DIALOG_FIRST_RUN) state->dialog = MKT_DIALOG_NONE;
}

static void category_dialogs(cui_ctx *ui, mkt_shell_state *state) {
    if (state->dialog == MKT_DIALOG_NONE) return;

        /* Book details now live on the book page. */


    if (state->dialog == MKT_DIALOG_EDIT_METADATA) {
        metadata_edit_dialog(ui, state);
        return;
    }

    if (state->dialog == MKT_DIALOG_NOTE_EDIT) {
        bool open = true;
        cui_dialog(ui, state->note_edit_id ? "Edit Note" : "New Note", &open,
                   .width = 520, .draggable = true, .resizable = true) {
            cui_input(ui, "note-title", state->note_edit_title, sizeof state->note_edit_title,
                      .label = "Title", .width = CUI_FILL);
            cui_textarea(ui, "note-body", state->note_edit_body, sizeof state->note_edit_body,
                         .label = "Body", .height = 120, .width = CUI_FILL);
            cui_input(ui, "note-page", state->note_edit_page, sizeof state->note_edit_page,
                      .label = mkt_tr(MKT_S_BOOK_PAGE_PAGE), .width = CUI_PX(100));
            cui_input(ui, "note-chapter", state->note_edit_chapter, sizeof state->note_edit_chapter,
                      .label = mkt_tr(MKT_S_BOOK_PAGE_CHAPTER), .width = CUI_FILL);
            cui_input(ui, "note-position", state->note_edit_position, sizeof state->note_edit_position,
                      .label = "Position", .width = CUI_FILL);
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) open = false;
                if (cui_button(ui, mkt_tr(MKT_S_METADATA_SAVE), .variant = CUI_BUTTON_PRIMARY)) {
                    int page = atoi(state->note_edit_page);
                    if (state->note_edit_id) {
                        (void)mkt_repo_notes_update(state->db, state->note_edit_id,
                                                    state->note_edit_title, state->note_edit_body,
                                                    page, state->note_edit_chapter,
                                                    state->note_edit_position);
                    } else if (state->details_loaded) {
                        (void)mkt_repo_notes_create(state->db, state->details.id,
                                                    state->note_edit_title, state->note_edit_body,
                                                    page, state->note_edit_chapter,
                                                    state->note_edit_position, NULL);
                    }
                    state->dialog = MKT_DIALOG_NONE;
                    state->page = MKT_PAGE_BOOK;
                }
            }
        }
        if (!open && state->dialog == MKT_DIALOG_NOTE_EDIT) {
            state->dialog = MKT_DIALOG_NONE;
            state->page = MKT_PAGE_BOOK;
        }
        return;
    }

    if (state->dialog == MKT_DIALOG_IMPORT_CONFLICT) {
        char description[1400];
        snprintf(description, sizeof description, mkt_tr(MKT_S_IMPORT_CONFLICT_DESC_FMT),
                 state->conflict_filename, state->conflict_dest);
        bool open = true;
        int choice = -1; /* mkt_import_conflict value, -1 none */
        cui_dialog(ui, mkt_tr(MKT_S_IMPORT_CONFLICT_TITLE), &open,
                   .description = description) {
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) {
                    choice = MKT_IMPORT_SKIP;
                }
                if (cui_button(ui, mkt_tr(MKT_S_IMPORT_KEEP_BOTH))) {
                    choice = MKT_IMPORT_KEEP_BOTH;
                }
                if (cui_button(ui, mkt_tr(MKT_S_IMPORT_OVERWRITE),
                               .variant = CUI_BUTTON_PRIMARY)) {
                    choice = MKT_IMPORT_OVERWRITE;
                }
            }
        }
        if (state->dialog == MKT_DIALOG_IMPORT_CONFLICT) {
            if (choice >= 0) {
                finish_import_conflict(state, (mkt_import_conflict)choice);
            } else if (!open) {
                finish_import_conflict(state, MKT_IMPORT_SKIP);
            }
        }
        return;
    }

    if (state->dialog == MKT_DIALOG_BOOK_CONFLICT) {
        char description[1400];
        snprintf(description, sizeof description, mkt_tr(MKT_S_IMPORT_CONFLICT_DESC_FMT),
                 state->conflict_filename, state->conflict_dest);
        bool open = true;
        int choice = -1;
        cui_dialog(ui, mkt_tr(MKT_S_IMPORT_CONFLICT_TITLE), &open,
                   .description = description) {
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) {
                    choice = MKT_IMPORT_SKIP;
                }
                if (cui_button(ui, mkt_tr(MKT_S_IMPORT_KEEP_BOTH))) {
                    choice = MKT_IMPORT_KEEP_BOTH;
                }
                if (cui_button(ui, mkt_tr(MKT_S_IMPORT_OVERWRITE),
                               .variant = CUI_BUTTON_PRIMARY)) {
                    choice = MKT_IMPORT_OVERWRITE;
                }
            }
        }
        if (state->dialog == MKT_DIALOG_BOOK_CONFLICT) {
            if (choice >= 0) {
                finish_book_conflict(state, (mkt_import_conflict)choice);
            } else if (!open) {
                finish_book_conflict(state, MKT_IMPORT_SKIP);
            }
        }
        return;
    }

    if (state->dialog == MKT_DIALOG_MOVE_BOOK) {
        const mkt_book_list_item *book = find_book(state, state->move_book_id);
        if (!book || !state->has_root || !state->root_valid) {
            state->dialog = MKT_DIALOG_NONE;
            return;
        }
        size_t cat_count = state->cats.count;
        const char **items = malloc((cat_count + 1) * sizeof *items);
        if (!items) {
            state->dialog = MKT_DIALOG_NONE;
            return;
        }
        items[0] = mkt_tr(MKT_S_IMPORT_DEST_ROOT);
        for (size_t i = 0; i < cat_count; i++) items[i + 1] = state->cats.items[i].rel_path;
        char description[1200];
        snprintf(description, sizeof description, mkt_tr(MKT_S_BOOK_MOVE_DESC_FMT),
                 book->filename);
        int sel = state->move_dest_index;
        if (sel < 0 || (size_t)sel > cat_count) sel = 0;
        state->move_dest_index = sel;
        bool open = true;
        bool confirm = false;
        cui_dialog(ui, mkt_tr(MKT_S_BOOK_MOVE_TITLE), &open, .description = description) {
            if (cui_select(ui, "move-book-dest", items, (int)(cat_count + 1), &sel,
                           .label = mkt_tr(MKT_S_BOOK_DEST_LABEL), .width = CUI_FILL)) {
                state->move_dest_index = sel;
            }
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) open = false;
                if (cui_button(ui, mkt_tr(MKT_S_BOOK_MOVE), .variant = CUI_BUTTON_PRIMARY)) {
                    confirm = true;
                }
            }
        }
        if (confirm) {
            char src[1024], dst[1024];
            snprintf(src, sizeof src, "%s", book->rel_path);
            dst[0] = '\0';
            if (state->move_dest_index > 0 &&
                (size_t)state->move_dest_index <= cat_count) {
                snprintf(dst, sizeof dst, "%s", items[state->move_dest_index]);
            }
            long long book_id = book->id;
            free(items);
            state->dialog = MKT_DIALOG_NONE;
            begin_book_op(state, book_id, src, dst, MKT_IMPORT_MOVE);
            return;
        }
        if (!open) state->dialog = MKT_DIALOG_NONE;
        free(items);
        return;
    }

    if (state->dialog == MKT_DIALOG_REMOVE_BOOK) {
        long long book_id = state->action_book_id > 0
            ? state->action_book_id : (state->details_loaded ? state->details.id : 0);
        const mkt_book_list_item *book = find_book(state, book_id);
        if (!book) {
            state->dialog = MKT_DIALOG_NONE;
            return;
        }
        bool back_to_details =
            (state->action_from_details || state->action_book_id <= 0) &&
            state->details_loaded;
        char description[1200];
        snprintf(description, sizeof description, mkt_tr(MKT_S_BOOK_REMOVE_DESC_FMT),
                 book->filename);
        bool open = true;
        cui_dialog(ui, mkt_tr(MKT_S_BOOK_REMOVE_TITLE), &open,
                   .description = description) {
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) {
                    state->page = back_to_details ? MKT_PAGE_BOOK : (state->book_return_page ? state->book_return_page : MKT_PAGE_LIBRARY);
                    if (state->dialog == MKT_DIALOG_NONE) {
                        state->action_book_id = 0;
                        state->action_from_details = false;
                    }
                }
                if (cui_button(ui, mkt_tr(MKT_S_BOOK_REMOVE_BUTTON))) {
                    do_remove_book(state, book_id);
                }
            }
        }
        if (!open && state->dialog == MKT_DIALOG_REMOVE_BOOK) {
            state->page = back_to_details ? MKT_PAGE_BOOK : (state->book_return_page ? state->book_return_page : MKT_PAGE_LIBRARY);
            if (state->dialog == MKT_DIALOG_NONE) {
                state->action_book_id = 0;
                state->action_from_details = false;
            }
        }
        return;
    }

    if (state->dialog == MKT_DIALOG_DELETE_BOOK_FILE) {
        long long book_id = state->action_book_id > 0
            ? state->action_book_id : (state->details_loaded ? state->details.id : 0);
        const mkt_book_list_item *book = find_book(state, book_id);
        if (!book) {
            state->dialog = MKT_DIALOG_NONE;
            return;
        }
        bool back_to_details =
            (state->action_from_details || state->action_book_id <= 0) &&
            state->details_loaded;
        char description[1200];
        snprintf(description, sizeof description, mkt_tr(MKT_S_BOOK_DELETE_DESC_FMT),
                 book->filename);
        bool open = true;
        cui_dialog(ui, mkt_tr(MKT_S_BOOK_DELETE_TITLE), &open,
                   .description = description) {
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) {
                    state->page = back_to_details ? MKT_PAGE_BOOK : (state->book_return_page ? state->book_return_page : MKT_PAGE_LIBRARY);
                    if (state->dialog == MKT_DIALOG_NONE) {
                        state->action_book_id = 0;
                        state->action_from_details = false;
                    }
                }
                if (cui_button(ui, mkt_tr(MKT_S_BOOK_DELETE_FILE),
                               .variant = CUI_BUTTON_DANGER)) {
                    do_delete_book_file(state, book_id);
                }
            }
        }
        if (!open && state->dialog == MKT_DIALOG_DELETE_BOOK_FILE) {
            state->page = back_to_details ? MKT_PAGE_BOOK : (state->book_return_page ? state->book_return_page : MKT_PAGE_LIBRARY);
            if (state->dialog == MKT_DIALOG_NONE) {
                state->action_book_id = 0;
                state->action_from_details = false;
            }
        }
        return;
    }

    if (state->dialog == MKT_DIALOG_NEW_CATEGORY) {
        bool open = true;
        cui_dialog(ui, mkt_tr(MKT_S_CATEGORIES_NEW_TITLE), &open) {
            cui_column(ui, .gap = 10) {
                if (cui_input(ui, "new-category-name", state->dialog_input,
                              sizeof state->dialog_input,
                              .label = mkt_tr(MKT_S_CATEGORIES_NEW_NAME),
                              .autofocus = true,
                              .error = state->dialog_error[0] ? state->dialog_error : NULL) & CUI_SUBMITTED) {
                    submit_new_category(state);
                }
                const mkt_category *selected = find_category(state, state->selected_id);
                if (selected) {
                    char label[600];
                    snprintf(label, sizeof label, mkt_tr(MKT_S_CATEGORIES_INSIDE_FMT),
                             selected->rel_path);
                    cui_checkbox(ui, label, &state->dialog_inside);
                }
            }
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) {
                    state->dialog = MKT_DIALOG_NONE;
                }
                if (cui_button(ui, mkt_tr(MKT_S_CATEGORIES_CREATE), .variant = CUI_BUTTON_PRIMARY)) {
                    submit_new_category(state);
                }
            }
        }
        if (!open && state->dialog == MKT_DIALOG_NEW_CATEGORY) state->dialog = MKT_DIALOG_NONE;
        return;
    }

    if (state->dialog == MKT_DIALOG_RENAME_CATEGORY) {
        bool open = true;
        cui_dialog(ui, mkt_tr(MKT_S_CATEGORIES_RENAME_TITLE), &open) {
            if (cui_input(ui, "rename-category-name", state->dialog_input,
                          sizeof state->dialog_input,
                          .label = mkt_tr(MKT_S_CATEGORIES_RENAME_LABEL),
                          .autofocus = true,
                          .error = state->dialog_error[0] ? state->dialog_error : NULL) & CUI_SUBMITTED) {
                submit_rename_category(state);
            }
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) {
                    state->dialog = MKT_DIALOG_NONE;
                }
                if (cui_button(ui, mkt_tr(MKT_S_CATEGORIES_RENAME), .variant = CUI_BUTTON_PRIMARY)) {
                    submit_rename_category(state);
                }
            }
        }
        if (!open && state->dialog == MKT_DIALOG_RENAME_CATEGORY) state->dialog = MKT_DIALOG_NONE;
        return;
    }

    if (state->dialog == MKT_DIALOG_DELETE_CATEGORY) {
        const mkt_category *cat = find_category(state, state->selected_id);
        if (!cat) {
            state->dialog = MKT_DIALOG_NONE;
            return;
        }
        char description[900];
        snprintf(description, sizeof description, mkt_tr(MKT_S_CATEGORIES_DELETE_DESC_FMT),
                 cat->rel_path);
        bool open = true;
        cui_dialog(ui, mkt_tr(MKT_S_CATEGORIES_DELETE_TITLE), &open,
                   .description = description) {
            if (state->dialog_error[0]) {
                cui_text(ui, state->dialog_error, .color = CUI_COLOR_DANGER);
            }
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) {
                    state->dialog = MKT_DIALOG_NONE;
                }
                if (cui_button(ui, mkt_tr(MKT_S_DELETE), .variant = CUI_BUTTON_DANGER)) {
                    submit_delete_category(state);
                }
            }
        }
        if (!open && state->dialog == MKT_DIALOG_DELETE_CATEGORY) state->dialog = MKT_DIALOG_NONE;
    }

    if (state->dialog == MKT_DIALOG_NEW_TAG) {
        bool open = true;
        cui_dialog(ui, mkt_tr(MKT_S_TAGS_NEW_TITLE), &open) {
            cui_column(ui, .gap = 10) {
                if (state->dialog_error[0]) {
                    cui_text(ui, state->dialog_error, .color = CUI_COLOR_DANGER);
                }
                cui_label(ui, mkt_tr(MKT_S_TAGS_NAME));
                search_canvas_result c = shaped_search_canvas(
                    ui, "tag-name", state->dialog_input,
                    mkt_tr(MKT_S_TAGS_NAME), state->tag_name_cursor, state->tag_name_anchor);
                state->tag_name_field_id = c.id;
                state->tag_name_field_active = true;
                if (c.clear_clicked) {
                    state->dialog_input[0] = '\0';
                    state->tag_name_cursor = 0;
                    state->tag_name_anchor = 0;
                    state->tag_name_field_dirty = true;
                } else if (c.clicked) {
                    size_t pos = search_cursor_for_x(ui, state->dialog_input, c.mouse_x, c.rect_w);
                    state->tag_name_cursor = pos;
                    state->tag_name_anchor = pos;
                }
            }
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) state->dialog = MKT_DIALOG_NONE;
                if (cui_button(ui, mkt_tr(MKT_S_TAGS_CREATE), .variant = CUI_BUTTON_PRIMARY)) {
                    submit_new_tag(state);
                }
            }
        }
        if (!open && state->dialog == MKT_DIALOG_NEW_TAG) {
            state->tag_name_field_active = false;
            state->dialog = MKT_DIALOG_NONE;
        }
        return;
    }

    if (state->dialog == MKT_DIALOG_RENAME_TAG) {
        bool open = true;
        cui_dialog(ui, mkt_tr(MKT_S_TAGS_RENAME_TITLE), &open) {
            if (state->dialog_error[0]) {
                cui_text(ui, state->dialog_error, .color = CUI_COLOR_DANGER);
            }
            cui_label(ui, mkt_tr(MKT_S_TAGS_NAME));
            search_canvas_result c = shaped_search_canvas(
                ui, "tag-name", state->dialog_input,
                mkt_tr(MKT_S_TAGS_NAME), state->tag_name_cursor, state->tag_name_anchor);
            state->tag_name_field_id = c.id;
            state->tag_name_field_active = true;
            if (c.clear_clicked) {
                state->dialog_input[0] = '\0';
                state->tag_name_cursor = 0;
                state->tag_name_anchor = 0;
                state->tag_name_field_dirty = true;
            } else if (c.clicked) {
                size_t pos = search_cursor_for_x(ui, state->dialog_input, c.mouse_x, c.rect_w);
                state->tag_name_cursor = pos;
                state->tag_name_anchor = pos;
            }
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) state->dialog = MKT_DIALOG_NONE;
                if (cui_button(ui, mkt_tr(MKT_S_CATEGORIES_RENAME), .variant = CUI_BUTTON_PRIMARY)) {
                    submit_rename_tag(state);
                }
            }
        }
        if (!open && state->dialog == MKT_DIALOG_RENAME_TAG) {
            state->tag_name_field_active = false;
            state->dialog = MKT_DIALOG_NONE;
        }
        return;
    }

    if (state->dialog == MKT_DIALOG_DELETE_TAG) {
        mkt_tag *t = NULL;
        for (size_t i = 0; i < state->tags.count; i++) {
            if (state->tags.items[i].id == state->tag_dialog_id) { t = &state->tags.items[i]; break; }
        }
        char description[512];
        snprintf(description, sizeof description, mkt_tr(MKT_S_TAGS_DELETE_DESC_FMT),
                 t ? t->name : "");
        bool open = true;
        cui_dialog(ui, mkt_tr(MKT_S_TAGS_DELETE_TITLE), &open, .description = description) {
            if (state->dialog_error[0]) cui_text(ui, state->dialog_error, .color = CUI_COLOR_DANGER);
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) state->dialog = MKT_DIALOG_NONE;
                if (cui_button(ui, mkt_tr(MKT_S_DELETE), .variant = CUI_BUTTON_DANGER)) {
                    submit_delete_tag(state);
                }
            }
        }
        if (!open && state->dialog == MKT_DIALOG_DELETE_TAG) state->dialog = MKT_DIALOG_NONE;
    }

    if (state->dialog == MKT_DIALOG_NEW_COLLECTION) {
        bool open = true;
        cui_dialog(ui, mkt_tr(MKT_S_COLLECTIONS_NEW_TITLE), &open) {
            cui_column(ui, .gap = 10) {
                if (state->dialog_error[0]) {
                    cui_text(ui, state->dialog_error, .color = CUI_COLOR_DANGER);
                }
                cui_label(ui, mkt_tr(MKT_S_COLLECTIONS_NAME));
                search_canvas_result c = shaped_search_canvas(
                    ui, "collection-name", state->collection_dialog_input,
                    mkt_tr(MKT_S_COLLECTIONS_NAME), state->collection_name_cursor,
                    state->collection_name_anchor);
                state->collection_name_field_id = c.id;
                state->collection_name_field_active = true;
                if (c.clear_clicked) {
                    state->collection_dialog_input[0] = '\0';
                    state->collection_name_cursor = 0;
                    state->collection_name_anchor = 0;
                    state->collection_name_field_dirty = true;
                } else if (c.clicked) {
                    size_t pos = search_cursor_for_x(ui, state->collection_dialog_input, c.mouse_x, c.rect_w);
                    state->collection_name_cursor = pos;
                    state->collection_name_anchor = pos;
                }
            }
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) state->dialog = MKT_DIALOG_NONE;
                if (cui_button(ui, mkt_tr(MKT_S_COLLECTIONS_CREATE), .variant = CUI_BUTTON_PRIMARY)) {
                    submit_new_collection(state);
                }
            }
        }
        if (!open && state->dialog == MKT_DIALOG_NEW_COLLECTION) {
            state->collection_name_field_active = false;
            state->dialog = MKT_DIALOG_NONE;
        }
        return;
    }

    if (state->dialog == MKT_DIALOG_RENAME_COLLECTION) {
        bool open = true;
        cui_dialog(ui, mkt_tr(MKT_S_COLLECTIONS_RENAME_TITLE), &open) {
            if (state->dialog_error[0]) {
                cui_text(ui, state->dialog_error, .color = CUI_COLOR_DANGER);
            }
            cui_label(ui, mkt_tr(MKT_S_COLLECTIONS_NAME));
            search_canvas_result c = shaped_search_canvas(
                ui, "collection-name", state->collection_dialog_input,
                mkt_tr(MKT_S_COLLECTIONS_NAME), state->collection_name_cursor,
                state->collection_name_anchor);
            state->collection_name_field_id = c.id;
            state->collection_name_field_active = true;
            if (c.clear_clicked) {
                state->collection_dialog_input[0] = '\0';
                state->collection_name_cursor = 0;
                state->collection_name_anchor = 0;
                state->collection_name_field_dirty = true;
            } else if (c.clicked) {
                size_t pos = search_cursor_for_x(ui, state->collection_dialog_input, c.mouse_x, c.rect_w);
                state->collection_name_cursor = pos;
                state->collection_name_anchor = pos;
            }
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) state->dialog = MKT_DIALOG_NONE;
                if (cui_button(ui, mkt_tr(MKT_S_CATEGORIES_RENAME), .variant = CUI_BUTTON_PRIMARY)) {
                    submit_rename_collection(state);
                }
            }
        }
        if (!open && state->dialog == MKT_DIALOG_RENAME_COLLECTION) {
            state->collection_name_field_active = false;
            state->dialog = MKT_DIALOG_NONE;
        }
        return;
    }

    if (state->dialog == MKT_DIALOG_DELETE_COLLECTION) {
        mkt_collection *c = NULL;
        for (size_t i = 0; i < state->collections.count; i++) {
            if (state->collections.items[i].id == state->collection_dialog_id) { c = &state->collections.items[i]; break; }
        }
        char description[512];
        snprintf(description, sizeof description, mkt_tr(MKT_S_COLLECTIONS_DELETE_DESC_FMT),
                 c ? c->name : "");
        bool open = true;
        cui_dialog(ui, mkt_tr(MKT_S_COLLECTIONS_DELETE_TITLE), &open, .description = description) {
            if (state->dialog_error[0]) cui_text(ui, state->dialog_error, .color = CUI_COLOR_DANGER);
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) state->dialog = MKT_DIALOG_NONE;
                if (cui_button(ui, mkt_tr(MKT_S_DELETE), .variant = CUI_BUTTON_DANGER)) {
                    submit_delete_collection(state);
                }
            }
        }
        if (!open && state->dialog == MKT_DIALOG_DELETE_COLLECTION) state->dialog = MKT_DIALOG_NONE;
        return;
    }

    if (state->dialog == MKT_DIALOG_NEW_READING_LIST) {
        bool open = true;
        cui_dialog(ui, mkt_tr(MKT_S_READING_LISTS_NEW_TITLE), &open) {
            cui_column(ui, .gap = 10) {
                if (state->dialog_error[0]) cui_text(ui, state->dialog_error, .color = CUI_COLOR_DANGER);
                cui_label(ui, mkt_tr(MKT_S_READING_LISTS_NAME));
                search_canvas_result c = shaped_search_canvas(
                    ui, "reading-list-name", state->reading_list_dialog_input,
                    mkt_tr(MKT_S_READING_LISTS_NAME), state->reading_list_name_cursor,
                    state->reading_list_name_anchor);
                state->reading_list_name_field_id = c.id;
                state->reading_list_name_field_active = true;
                if (c.clear_clicked) {
                    state->reading_list_dialog_input[0] = '\0';
                    state->reading_list_name_cursor = 0;
                    state->reading_list_name_anchor = 0;
                    state->reading_list_name_field_dirty = true;
                } else if (c.clicked) {
                    size_t pos = search_cursor_for_x(ui, state->reading_list_dialog_input, c.mouse_x, c.rect_w);
                    state->reading_list_name_cursor = pos;
                    state->reading_list_name_anchor = pos;
                }
            }
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) state->dialog = MKT_DIALOG_NONE;
                if (cui_button(ui, mkt_tr(MKT_S_READING_LISTS_CREATE), .variant = CUI_BUTTON_PRIMARY)) {
                    submit_new_reading_list(state);
                }
            }
        }
        if (!open && state->dialog == MKT_DIALOG_NEW_READING_LIST) {
            state->reading_list_name_field_active = false;
            state->dialog = MKT_DIALOG_NONE;
        }
        return;
    }

    if (state->dialog == MKT_DIALOG_RENAME_READING_LIST) {
        bool open = true;
        cui_dialog(ui, mkt_tr(MKT_S_READING_LISTS_RENAME_TITLE), &open) {
            if (state->dialog_error[0]) cui_text(ui, state->dialog_error, .color = CUI_COLOR_DANGER);
            cui_label(ui, mkt_tr(MKT_S_READING_LISTS_NAME));
            search_canvas_result c = shaped_search_canvas(
                ui, "reading-list-name", state->reading_list_dialog_input,
                mkt_tr(MKT_S_READING_LISTS_NAME), state->reading_list_name_cursor,
                state->reading_list_name_anchor);
            state->reading_list_name_field_id = c.id;
            state->reading_list_name_field_active = true;
            if (c.clear_clicked) {
                state->reading_list_dialog_input[0] = '\0';
                state->reading_list_name_cursor = 0;
                state->reading_list_name_anchor = 0;
                state->reading_list_name_field_dirty = true;
            } else if (c.clicked) {
                size_t pos = search_cursor_for_x(ui, state->reading_list_dialog_input, c.mouse_x, c.rect_w);
                state->reading_list_name_cursor = pos;
                state->reading_list_name_anchor = pos;
            }
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) state->dialog = MKT_DIALOG_NONE;
                if (cui_button(ui, mkt_tr(MKT_S_CATEGORIES_RENAME), .variant = CUI_BUTTON_PRIMARY)) {
                    submit_rename_reading_list(state);
                }
            }
        }
        if (!open && state->dialog == MKT_DIALOG_RENAME_READING_LIST) {
            state->reading_list_name_field_active = false;
            state->dialog = MKT_DIALOG_NONE;
        }
        return;
    }

    if (state->dialog == MKT_DIALOG_DELETE_READING_LIST) {
        mkt_reading_list *rl = NULL;
        for (size_t i = 0; i < state->reading_lists.count; i++) {
            if (state->reading_lists.items[i].id == state->reading_list_dialog_id) { rl = &state->reading_lists.items[i]; break; }
        }
        char description[512];
        snprintf(description, sizeof description, mkt_tr(MKT_S_READING_LISTS_DELETE_DESC_FMT),
                 rl ? rl->name : "");
        bool open = true;
        cui_dialog(ui, mkt_tr(MKT_S_READING_LISTS_DELETE_TITLE), &open, .description = description) {
            if (state->dialog_error[0]) cui_text(ui, state->dialog_error, .color = CUI_COLOR_DANGER);
            cui_dialog_footer(ui) {
                if (cui_button(ui, mkt_tr(MKT_S_CANCEL))) state->dialog = MKT_DIALOG_NONE;
                if (cui_button(ui, mkt_tr(MKT_S_DELETE), .variant = CUI_BUTTON_DANGER)) {
                    submit_delete_reading_list(state);
                }
            }
        }
        if (!open && state->dialog == MKT_DIALOG_DELETE_READING_LIST) state->dialog = MKT_DIALOG_NONE;
        return;
    }

    if (state->dialog == MKT_DIALOG_MISSING_PROMPT) {
        char desc[256];
        snprintf(desc, sizeof desc, "%d files are missing from the library.", (int)state->stats_missing_books);
        bool open = true;
        cui_dialog(ui, "Missing Files", &open, .description = desc) {
            cui_dialog_footer(ui) {
                if (cui_button(ui, "Later")) state->dialog = MKT_DIALOG_NONE;
                if (cui_button(ui, "Review", .variant = CUI_BUTTON_PRIMARY)) {
                    state->page = MKT_PAGE_MISSING;
                    missing_page_load(state);
                    state->dialog = MKT_DIALOG_NONE;
                }
            }
        }
        if (!open && state->dialog == MKT_DIALOG_MISSING_PROMPT) state->dialog = MKT_DIALOG_NONE;
    }
}

/* ------------------------------------------------------------------------ */
/* Sidebar and pages                                                         */
/* ------------------------------------------------------------------------ */

static void nav_item(cui_ctx *ui, mkt_shell_state *state, mkt_page page) {
    if (cui_nav_item(ui, mkt_tr(g_page_labels[page]),
                     .icon = g_page_icons[page],
                     .selected = state->page == page,
                     .group = "main")) {
        state->page = page;
        state->drawer_open = false;
        state->message[0] = '\0';
        state->dialog = MKT_DIALOG_NONE;
        if (state->category_page_open) mkt_shell_close_category_page(state);
    }
}

static void sidebar(cui_ctx *ui, mkt_shell_state *state, bool full_width) {
    cui_column(ui,
               .width = full_width ? CUI_FILL : CUI_PX(MKT_SIDEBAR_WIDTH),
               .height = CUI_FILL,
               .pad = 12,
               .gap = 2,
               .bg = CUI_COLOR_SURFACE_MUTED) {
        cui_box(ui, .pad_x = 8, .pad_y = 8) {
            cui_texture sidebar_logo = mkt_ui_load_logo(ui);
            cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER) {
                if (sidebar_logo) cui_image(ui, sidebar_logo, .width = CUI_PX(28), .height = CUI_PX(28));
                cui_text(ui, mkt_tr(MKT_S_APP_NAME),
                         .font = CUI_FONT_DISPLAY,
                         .size = 24,
                         .align = CUI_TEXT_LEFT,
                         .direction = CUI_DIRECTION_AUTO);
            }
        }
        cui_gap(ui, 8);
        cui_nav_section(ui, mkt_tr(MKT_S_NAV_SECTION_LIBRARY));
        nav_item(ui, state, MKT_PAGE_LIBRARY);
        nav_item(ui, state, MKT_PAGE_CATEGORIES);
        nav_item(ui, state, MKT_PAGE_COLLECTIONS);
        cui_gap(ui, 8);
        cui_nav_section(ui, mkt_tr(MKT_S_NAV_SECTION_READING));
        nav_item(ui, state, MKT_PAGE_READING_LIST);
        nav_item(ui, state, MKT_PAGE_CURRENTLY_READING);
        cui_gap(ui, 8);
        cui_nav_section(ui, mkt_tr(MKT_S_NAV_SECTION_ORGANIZE));
        nav_item(ui, state, MKT_PAGE_TAGS);
        nav_item(ui, state, MKT_PAGE_AUTHORS);
        nav_item(ui, state, MKT_PAGE_PUBLISHERS);
        nav_item(ui, state, MKT_PAGE_COUNTRIES);
        nav_item(ui, state, MKT_PAGE_YEARS);
        cui_spacer(ui);
        cui_separator(ui);
        cui_gap(ui, 2);
        nav_item(ui, state, MKT_PAGE_SETTINGS);
        nav_item(ui, state, MKT_PAGE_ABOUT);
    }
}

static void page_content(cui_ctx *ui, mkt_shell_state *state, bool narrow) {
    const mkt_string_id label = g_page_labels[state->page];
    cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .pad = 24, .gap = 16, .bg = CUI_COLOR_BACKGROUND) {
        cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER) {
            if (narrow) {
                if (cui_button(ui, mkt_tr(MKT_S_NAV_MENU),
                               .icon = CUI_ICON_MENU,
                               .variant = CUI_BUTTON_GHOST)) {
                    state->drawer_open = true;
                }
            }
            cui_heading(ui, mkt_tr(label), 2);
        }
        if (state->page == MKT_PAGE_LIBRARY) {
            cui_scroll(ui, .id = "library-scroll", .gap = 16) {
                library_page(ui, state);
            }
        } else if (state->page == MKT_PAGE_CATEGORIES) {
            cui_scroll(ui, .id = "categories-scroll", .gap = 16) {
                categories_page(ui, state);
            }
        } else if (state->page == MKT_PAGE_SETTINGS) {
            cui_scroll(ui, .id = "settings-scroll", .gap = 16) { settings_page(ui, state); }
        } else if (state->page == MKT_PAGE_ABOUT) {
            cui_scroll(ui, .id = "about-scroll", .gap = 16) { about_page(ui, state); }
        } else if (state->page == MKT_PAGE_MISSING) {
            cui_scroll(ui, .id = "missing-scroll", .gap = 16) {
                missing_page(ui, state);
            }
        } else if (state->page == MKT_PAGE_DUPLICATES) {
            cui_scroll(ui, .id = "duplicates-scroll", .gap = 16) {
                duplicates_page(ui, state);
            }
        } else if (state->page == MKT_PAGE_TAGS) {
            cui_scroll(ui, .id = "tags-scroll", .gap = 16) {
                tags_page(ui, state);
            }
        } else if (state->page == MKT_PAGE_COLLECTIONS) {
            cui_scroll(ui, .id = "collections-scroll", .gap = 16) {
                collections_page(ui, state);
            }
        } else if (state->page == MKT_PAGE_READING_LIST) {
            cui_scroll(ui, .id = "reading-lists-scroll", .gap = 16) {
                reading_lists_page(ui, state);
            }
        } else if (state->page == MKT_PAGE_BOOK) {
            book_page(ui, state);
        } else if (state->page == MKT_PAGE_CURRENTLY_READING) {
            cui_scroll(ui, .id = "currently-reading-scroll", .gap = 16) {
                currently_reading_page(ui, state);
            }
        } else if (state->page == MKT_PAGE_AUTHORS) {
            cui_scroll(ui, .id = "authors-scroll", .gap = 16) { authors_page(ui, state); }
        } else if (state->page == MKT_PAGE_PUBLISHERS) {
            cui_scroll(ui, .id = "publishers-scroll", .gap = 16) { publishers_page(ui, state); }
        } else if (state->page == MKT_PAGE_COUNTRIES) {
            cui_scroll(ui, .id = "countries-scroll", .gap = 16) { countries_page(ui, state); }
        } else if (state->page == MKT_PAGE_YEARS) {
            cui_scroll(ui, .id = "years-scroll", .gap = 16) { years_page(ui, state); }
        } else {
            cui_card(ui, .gap = 8) {
                cui_label(ui, mkt_tr(label));
                cui_secondary(ui, mkt_tr(MKT_S_PLACEHOLDER));
            }
        }
    }
}

void mkt_shell_render(cui_ctx *ui, mkt_shell_state *state, const mkt_config *cfg) {
    (void)cfg;
    state->search_field_active = false;
    state->category_search_field_active = false;
    cui_set_input_hook(ui, search_input_hook, state);
    static const cui_accent accent_map[] = {
        CUI_ACCENT_NEUTRAL, CUI_ACCENT_VIOLET, CUI_ACCENT_BLUE, CUI_ACCENT_GREEN,
        CUI_ACCENT_AMBER, CUI_ACCENT_ORANGE, CUI_ACCENT_CORAL, CUI_ACCENT_ROSE
    };
    if (state->follow_system_theme) {
        cui_app_follow_system_theme(NULL, true);
    } else {
        cui_set_theme(ui, state->theme_mode ? CUI_THEME_DARK : CUI_THEME_LIGHT);
        cui_set_accent(ui, accent_map[state->accent_index]);
    }
    const mkt_reader_palette *rp = mkt_reader_palette_by_id(state->reader_palette_id);
    if (rp) {
        cui_theme *t = cui_theme_get(ui);
        t->colors[CUI_TOKEN_BACKGROUND] = CUI_RGB(rp->paper_background);
        t->colors[CUI_TOKEN_SURFACE] = CUI_RGB(rp->reader_background);
        t->colors[CUI_TOKEN_SURFACE_RAISED] = CUI_RGB(rp->reader_background);
        t->colors[CUI_TOKEN_SURFACE_MUTED] = CUI_RGB(rp->reader_background);
        t->colors[CUI_TOKEN_FOREGROUND] = CUI_RGB(rp->primary_text);
        t->colors[CUI_TOKEN_TEXT_SECONDARY] = CUI_RGB(rp->secondary_text);
        t->colors[CUI_TOKEN_TEXT_MUTED] = CUI_RGB(rp->secondary_text);
        t->colors[CUI_TOKEN_ACCENT] = CUI_RGB(rp->accent);
        t->colors[CUI_TOKEN_ACCENT_STRONG] = CUI_RGB(rp->accent);
        t->colors[CUI_TOKEN_ACCENT_SUBTLE] = CUI_RGB(rp->accent);
    }
    mkt_strings_set_language(state->ui_language == 1 ? MKT_LANG_AR : MKT_LANG_EN);
    mkt_cover_cache_begin_frame(ui, &state->cover_cache);

    /* Advance background work, and rescan when the watcher reports changes. */
    if (state->db) {
        poll_import(state);
        poll_scan(state);
        if (!state->scan_job && !state->import_job && state->watcher &&
            mkt_fs_watcher_take_change(state->watcher)) {
            start_scan(state);
        }
        /* Keep the interface awake while importing, scanning, or watching. */
        if (state->scan_job || state->import_job) cui_request_wakeup(ui, 0.1f);
        else if (state->watcher) cui_request_wakeup(ui, 0.4f);
    }

    handle_library_shortcuts(ui, state);

    bool narrow = cui_viewport_size(ui).x < MKT_NARROW_WIDTH;

    cui_row(ui, .width = CUI_FILL, .height = CUI_FILL, .align = CUI_ALIGN_STRETCH,
            .direction = state->ui_language == 1 ? CUI_DIRECTION_RTL : CUI_DIRECTION_LTR) {
        if (!narrow) {
            sidebar(ui, state, false);
            cui_separator(ui);
        }
        page_content(ui, state, narrow);
    }

    if (narrow) {
        cui_sheet(ui, mkt_tr(MKT_S_NAV_MENU), &state->drawer_open,
                  .side = CUI_SIDE_LEFT, .size = 280) {
            sidebar(ui, state, true);
        }
    }

    if (state->first_run_prompt && state->dialog == MKT_DIALOG_NONE) {
        state->first_run_prompt = false;
        state->first_run_lang = state->ui_language;
        state->first_run_theme = state->theme_mode;
        state->dialog = MKT_DIALOG_FIRST_RUN;
    }
    if (state->stats_missing_books > 0 && !state->missing_prompt_shown &&
        state->dialog == MKT_DIALOG_NONE) {
        state->missing_prompt_shown = true;
        state->dialog = MKT_DIALOG_MISSING_PROMPT;
    }
    category_dialogs(ui, state);
    first_run_dialog(ui, state);
}

void mkt_ui_apply_fonts(cui_ctx *ui, const mkt_shell_state *state) {
    if (!ui) return;
    if (!g_default_captured) {
        if (ui->roles[CUI_FONT_BODY] >= 0) g_default_body = CUI__USER_FONT_BASE + ui->roles[CUI_FONT_BODY];
        if (ui->roles[CUI_FONT_MEDIUM] >= 0) g_default_medium = CUI__USER_FONT_BASE + ui->roles[CUI_FONT_MEDIUM];
        if (ui->roles[CUI_FONT_DISPLAY] >= 0) g_default_display = CUI__USER_FONT_BASE + ui->roles[CUI_FONT_DISPLAY];
        g_default_captured = 1;
    }
    int arabic_locale = (state && state->ui_language == 1);

    /* Load downloaded fonts if selected and cached. */
    cui_font en_font = -1;
    if (state && state->font_en[0]) {
        const mkt_font_entry *e = mkt_font_catalog_find(state->font_en);
        if (e) {
            char path[2048];
            if (mkt_font_cache_path(e->family, e->filename, path, sizeof path)) {
                FILE *f = fopen(path, "rb");
                if (f) { fclose(f); en_font = cui_font_load_file(ui, path); }
                else { MKT_LOG_WARN("Cached English font missing: %s", path); }
                if (en_font < 0 && f) { MKT_LOG_WARN("Failed to load English font: %s", path); }
            } else { MKT_LOG_WARN("Could not resolve English font cache path"); }
        } else { MKT_LOG_WARN("Unknown English font selection: %s", state->font_en); }
    }
    cui_font ar_font = -1;
    if (state && state->font_ar[0]) {
        const mkt_font_entry *e = mkt_font_catalog_find(state->font_ar);
        if (e) {
            char path[2048];
            if (mkt_font_cache_path(e->family, e->filename, path, sizeof path)) {
                FILE *f = fopen(path, "rb");
                if (f) { fclose(f); ar_font = cui_font_load_file(ui, path); }
                else { MKT_LOG_WARN("Cached Arabic font missing: %s", path); }
                if (ar_font < 0 && f) { MKT_LOG_WARN("Failed to load Arabic font: %s", path); }
            } else { MKT_LOG_WARN("Could not resolve Arabic font cache path"); }
        } else { MKT_LOG_WARN("Unknown Arabic font selection: %s", state->font_ar); }
    }
    /* System Arabic fallback (last resort). */
    cui_font sys_ar = -1;
    static const char *const candidates[] = { "segoeui.ttf", "arial.ttf", "tahoma.ttf" };
    for (size_t i = 0; i < sizeof candidates / sizeof candidates[0]; i++) {
        char path[1200];
        if (!mkt_system_font_path(candidates[i], path, sizeof path)) continue;
        sys_ar = cui_font_load_file(ui, path);
        if (sys_ar >= 0) break;
    }

    if (arabic_locale) {
        /* Use the chosen English font as primary so Latin letters use it;
           Arabic glyphs fall back to the Arabic/system Arabic font. */
        cui_font primary;
        if (en_font >= 0) primary = en_font;
        else primary = g_default_body; /* Inter (CUI default) for English letters */
        cui_font_set_role(ui, CUI_FONT_BODY, primary);
        cui_font_set_role(ui, CUI_FONT_MEDIUM, primary);
        cui_font_set_role(ui, CUI_FONT_DISPLAY, primary);
        /* Clear stale fallbacks on the primary font before re-adding. */
        cui_font_clear_fallbacks(ui, primary);
        /* Fallbacks for Arabic glyphs. */
        if (ar_font >= 0 && ar_font != primary) {
            cui_font_add_fallback(ui, CUI_FONT_BODY, ar_font);
            cui_font_add_fallback(ui, CUI_FONT_MEDIUM, ar_font);
            cui_font_add_fallback(ui, CUI_FONT_DISPLAY, ar_font);
        }
        if (sys_ar >= 0 && sys_ar != primary && sys_ar != ar_font) {
            cui_font_add_fallback(ui, CUI_FONT_BODY, sys_ar);
            cui_font_add_fallback(ui, CUI_FONT_MEDIUM, sys_ar);
            cui_font_add_fallback(ui, CUI_FONT_DISPLAY, sys_ar);
        }
    } else {
        /* English primary. */
        if (en_font >= 0) {
            cui_font_set_role(ui, CUI_FONT_BODY, en_font);
            cui_font_set_role(ui, CUI_FONT_MEDIUM, en_font);
            cui_font_set_role(ui, CUI_FONT_DISPLAY, en_font);
        } else {
            cui_font_set_role(ui, CUI_FONT_BODY, g_default_body);
            cui_font_set_role(ui, CUI_FONT_MEDIUM, g_default_medium);
            cui_font_set_role(ui, CUI_FONT_DISPLAY, g_default_display);
        }
        /* Fallbacks for Arabic glyphs. */
        if (ar_font >= 0) {
            cui_font_add_fallback(ui, CUI_FONT_BODY, ar_font);
            cui_font_add_fallback(ui, CUI_FONT_MEDIUM, ar_font);
            cui_font_add_fallback(ui, CUI_FONT_DISPLAY, ar_font);
        }
        if (sys_ar >= 0) {
            cui_font_add_fallback(ui, CUI_FONT_BODY, sys_ar);
            cui_font_add_fallback(ui, CUI_FONT_MEDIUM, sys_ar);
            cui_font_add_fallback(ui, CUI_FONT_DISPLAY, sys_ar);
        }
    }
    /* Apply UI font size scale. */
    cui_theme *theme = cui_theme_get(ui);
    if (theme) theme->font_scale = (state && state->font_size > 0) ? (state->font_size / 100.0f) : 1.0f;
}

#ifdef _WIN32
static void font_dl_progress(void *user, double frac) {
    mkt_shell_state *state = (mkt_shell_state *)user;
    if (!state) return;
    EnterCriticalSection(&g_font_dl_lock);
    state->font_download_progress = (frac < 0.0) ? -1.0f : (float)frac;
    LeaveCriticalSection(&g_font_dl_lock);
}

static DWORD WINAPI font_download_worker(LPVOID arg) {
    mkt_shell_state *state = (mkt_shell_state *)arg;
    if (!state) return 0;
    char url[2048], path[2048], family[128];
    int lang;
    EnterCriticalSection(&g_font_dl_lock);
    snprintf(url, sizeof url, "%s", state->font_download_url);
    snprintf(path, sizeof path, "%s", state->font_download_path);
    snprintf(family, sizeof family, "%s", state->font_download_family);
    lang = state->font_download_lang;
    LeaveCriticalSection(&g_font_dl_lock);

    bool ok = mkt_http_download_ex(url, path, font_dl_progress, state);

    EnterCriticalSection(&g_font_dl_lock);
    state->font_download_success = ok;
    if (ok) {
        if (lang == 0) {
            snprintf(state->font_en, sizeof state->font_en, "%s", family);
            if (state->db) mkt_settings_set(state->db, MKT_SETTINGS_KEY_FONT_EN, family);
        } else {
            snprintf(state->font_ar, sizeof state->font_ar, "%s", family);
            if (state->db) mkt_settings_set(state->db, MKT_SETTINGS_KEY_FONT_AR, family);
        }
    } else {
        state->font_download_failed = true;
    }
    state->font_download_done = true;
    state->font_download_active = false;
    LeaveCriticalSection(&g_font_dl_lock);
    return 0;
}
#endif
