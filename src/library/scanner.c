#include "library/scanner.h"

#include "app/log.h"
#include "library/category_fs.h"
#include "library/cover_store.h"
#include "metadata/cover_gen.h"
#include "library/library_root.h"
#include "metadata/metadata.h"
#include "platform/data_dir.h"
#include "platform/win_path.h"
#include "storage/repo_books.h"
#include "storage/repo_categories.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wchar.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>
#endif

#define MKT_SCAN_BATCH 100

/* ------------------------------------------------------------------------ */
/* Small hash map: rel_path_key -> index in the rows array                  */
/* ------------------------------------------------------------------------ */

typedef struct scan_map {
    int *slots; /* -1 means empty */
    size_t cap;
    size_t used;
} scan_map;

static void map_free(scan_map *map) {
    free(map->slots);
    map->slots = NULL;
    map->cap = 0;
    map->used = 0;
}

static size_t hash_key(const char *key) {
    /* FNV-1a */
    size_t h = (size_t)2166136261u;
    for (const unsigned char *p = (const unsigned char *)key; *p; p++) {
        h ^= (size_t)*p;
        h *= (size_t)16777619u;
    }
    return h;
}

static bool map_rehash(scan_map *map, const mkt_book_scan_rows *rows, size_t new_cap) {
    int *slots = malloc(new_cap * sizeof *slots);
    if (!slots) return false;
    for (size_t i = 0; i < new_cap; i++) slots[i] = -1;
    for (size_t i = 0; i < map->cap; i++) {
        int idx = map->slots[i];
        if (idx < 0) continue;
        size_t mask = new_cap - 1;
        size_t pos = hash_key(rows->items[idx].rel_path_key) & mask;
        while (slots[pos] >= 0) pos = (pos + 1) & mask;
        slots[pos] = idx;
    }
    free(map->slots);
    map->slots = slots;
    map->cap = new_cap;
    return true;
}

static int map_find(const scan_map *map, const mkt_book_scan_rows *rows, const char *key) {
    if (!map->slots || map->cap == 0) return -1;
    size_t mask = map->cap - 1;
    size_t pos = hash_key(key) & mask;
    for (size_t n = 0; n < map->cap; n++) {
        int idx = map->slots[pos];
        if (idx < 0) return -1;
        if (strcmp(rows->items[idx].rel_path_key, key) == 0) return idx;
        pos = (pos + 1) & mask;
    }
    return -1;
}

static bool map_put(scan_map *map, const mkt_book_scan_rows *rows, int idx) {
    if (map->cap == 0 || (map->used + 1) * 10 >= map->cap * 7) {
        size_t next = map->cap ? map->cap * 2 : 64;
        if (!map_rehash(map, rows, next)) return false;
    }
    size_t mask = map->cap - 1;
    size_t pos = hash_key(rows->items[idx].rel_path_key) & mask;
    while (map->slots[pos] >= 0) pos = (pos + 1) & mask;
    map->slots[pos] = idx;
    map->used++;
    return true;
}

/* ------------------------------------------------------------------------ */
/* Scan context                                                             */
/* ------------------------------------------------------------------------ */

typedef struct scan_ctx {
    mkt_db *db;
    const char *root;
    const mkt_scan_hooks *hooks;
    mkt_scan_report *report;
    mkt_book_scan_rows rows;
    bool *seen;
    size_t seen_cap;
    scan_map map;
    mkt_category_list cats;
    int pending;
    bool cancelled;
    mkt_error db_error;
    double last_notify; /* last progress notification time in seconds */
} scan_ctx;

static void notify_progress(scan_ctx *ctx) {
    if (ctx->hooks && ctx->hooks->progress) {
        ctx->hooks->progress(ctx->hooks->user, ctx->report);
    }
}

static bool check_cancel(scan_ctx *ctx) {
    if (ctx->cancelled) return true;
    if (ctx->hooks && ctx->hooks->cancelled && ctx->hooks->cancelled(ctx->hooks->user)) {
        ctx->cancelled = true;
    }
    return ctx->cancelled;
}

static void record_error(scan_ctx *ctx, const char *rel, const char *message) {
    ctx->report->errors++;
    snprintf(ctx->report->last_error, sizeof ctx->report->last_error, "%s", message);
    if (rel && rel[0]) {
        snprintf(ctx->report->current, sizeof ctx->report->current, "%s", rel);
    }
    MKT_LOG_WARN("Scan skipped %s: %s", rel && rel[0] ? rel : "(item)", message);
    mkt_repo_scan_error_add(ctx->db, rel ? rel : "", message);
    if (ctx->hooks) notify_progress(ctx);
}

static bool flush_batch(scan_ctx *ctx) {
    if (ctx->pending <= 0) return true;
    if (mkt_db_commit(ctx->db) != MKT_OK) {
        ctx->db_error = MKT_ERR_IO;
        return false;
    }
    ctx->pending = 0;
    ctx->report->revision++;
    if (mkt_db_begin(ctx->db) != MKT_OK) {
        ctx->db_error = MKT_ERR_IO;
        return false;
    }
    return true;
}

static long long category_id_for_dir(const scan_ctx *ctx, const char *dir_rel) {
    if (!dir_rel || dir_rel[0] == '\0') return 0;
    char key[1024];
    if (!mkt_path_key(dir_rel, key, sizeof key)) return 0;
    for (size_t i = 0; i < ctx->cats.count; i++) {
        if (strcmp(ctx->cats.items[i].rel_path_key, key) == 0) return ctx->cats.items[i].id;
    }
    return 0;
}

static const char *format_from_name(const char *filename) {
    const char *dot = strrchr(filename, '.');
    if (!dot) return NULL;
    const char *ext = dot + 1;
    char low[8];
    size_t n = 0;
    while (ext[n] && n + 1 < sizeof low) {
        char c = ext[n];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        low[n] = c;
        n++;
    }
    low[n] = '\0';
    if (strcmp(low, "pdf") == 0) return "pdf";
    if (strcmp(low, "doc") == 0) return "doc";
    if (strcmp(low, "docx") == 0) return "docx";
    if (strcmp(low, "epub") == 0) return "epub";
    return NULL;
}

static const char *file_stem(const char *filename, char *out, size_t cap) {
    size_t len = strlen(filename);
    const char *dot = strrchr(filename, '.');
    if (dot && dot > filename) len = (size_t)(dot - filename);
    if (len >= cap) len = cap - 1;
    memcpy(out, filename, len);
    out[len] = '\0';
    return out;
}

/* Extract or generate the cover for one book. Cover failures are logged and
 * never stop the scan or remove the book record. */
static bool scan_file_content_hash(scan_ctx *ctx, const char *rel, char *out, size_t out_cap) {
    char full[2200];
    if (!mkt_path_join(ctx->root, rel, full, sizeof full)) return false;
#ifdef _WIN32
    wchar_t wfull[2200];
    if (!mkt_win32_utf8_to_wide(full, wfull, 2200)) return false;
    FILE *f = _wfopen(wfull, L"rb");
#else
    FILE *f = fopen(full, "rb");
#endif
    if (!f) return false;
    unsigned char buf[65536];
    size_t got;
    unsigned long long sz = 0;
    unsigned long long hash = 1469598103934665603ULL;
    while ((got = fread(buf, 1, sizeof buf, f)) > 0) {
        for (size_t i = 0; i < got; i++) { hash ^= buf[i]; hash *= 1099511628211ULL; }
        sz += got;
    }
    fclose(f);
    snprintf(out, out_cap, "%016llx-%llu", (unsigned long long)hash, (unsigned long long)sz);
    return true;
}

static void process_cover(scan_ctx *ctx, long long id, const char *rel, const char *filename,
                          const char *format, const char *title, const char *author) {
    char full[2200];
    if (!mkt_path_join(ctx->root, rel, full, sizeof full)) return;
    char fallback[256];
    if (!title || !title[0]) title = file_stem(filename, fallback, sizeof fallback);
    (void)mkt_cover_store_process(ctx->db, id, full, format, title, author ? author : "");
}

/* Generate a cheap title-based cover only. Used during discovery so books
 * appear with a cover before enrichment runs. Never replaces a custom or
 * extracted cover. Returns true when a cover was saved. */
static bool cheap_cover(scan_ctx *ctx, long long id, const char *filename) {
    char current_path[260], current_kind[16];
    if (mkt_repo_books_get_cover(ctx->db, id, current_path, sizeof current_path,
                                 current_kind, sizeof current_kind) == MKT_OK) {
        if (strcmp(current_kind, "custom") == 0 || strcmp(current_kind, "extracted") == 0) {
            return false;
        }
    }
    char fallback[256];
    file_stem(filename, fallback, sizeof fallback);
    mkt_cover_image img;
    memset(&img, 0, sizeof img);
    if (!mkt_cover_generate(fallback, "", &img)) return false;
    char rel[260];
    bool saved = mkt_cover_store_save(id, &img, rel, sizeof rel);
    mkt_cover_image_free(&img);
    if (!saved) return false;
    return mkt_repo_books_set_cover(ctx->db, id, rel, "generated") == MKT_OK;
}

/* Read document metadata for one file and store it. Failures are logged and
 * marked as checked so unchanged broken files are not read again. */
static void extract_metadata(scan_ctx *ctx, long long id, const char *rel,
                             const char *filename, const char *format, bool need_cover) {
    char full[2200];
    ctx->report->metadata_read++;
    if (!mkt_path_join(ctx->root, rel, full, sizeof full)) {
        MKT_LOG_WARN("Metadata skipped for %s: path too long", rel);
        if (mkt_repo_books_mark_metadata_checked(ctx->db, id) != MKT_OK) {
            ctx->db_error = MKT_ERR_IO;
        }
        if (need_cover) process_cover(ctx, id, rel, filename, format, NULL, NULL);
        return;
    }
    mkt_metadata meta;
    mkt_metadata_init(&meta);
    mkt_error err = mkt_metadata_read(full, format, &meta);
    if (err == MKT_OK) {
        mkt_book_metadata_values values;
        memset(&values, 0, sizeof values);
        values.title = meta.title;
        values.language = meta.language;
        values.identifiers = meta.identifiers;
        values.description = meta.description;
        values.raw_metadata = meta.raw;
        values.pub_year = meta.pub_year;
        values.page_count = meta.page_count;
        values.publisher = meta.publisher;
        const char *authors[MKT_META_MAX_AUTHORS];
        for (size_t i = 0; i < meta.author_count; i++) authors[i] = meta.authors[i];
        values.authors = (const char *const *)authors;
        values.author_count = meta.author_count;
        if (mkt_repo_books_set_metadata(ctx->db, id, &values) != MKT_OK) {
            ctx->db_error = MKT_ERR_IO;
        }
    } else {
        MKT_LOG_WARN("Metadata for %s could not be read: %s", rel,
                     meta.error[0] ? meta.error : mkt_error_name(err));
        if (mkt_repo_books_mark_metadata_checked(ctx->db, id) != MKT_OK) {
            ctx->db_error = MKT_ERR_IO;
        }
    }
    if (need_cover && ctx->db_error == MKT_OK) {
        const char *title = meta.title;
        const char *author = meta.author_count > 0 ? meta.authors[0] : "";
        process_cover(ctx, id, rel, filename, format, title, author);
    }
    mkt_metadata_init(&meta);
}

static bool append_seen(scan_ctx *ctx, bool value) {
    if (ctx->rows.count > ctx->seen_cap) {
        size_t next = ctx->seen_cap ? ctx->seen_cap * 2 : 128;
        while (next < ctx->rows.count) next *= 2;
        bool *grown = realloc(ctx->seen, next * sizeof *grown);
        if (!grown) return false;
        ctx->seen = grown;
        ctx->seen_cap = next;
    }
    ctx->seen[ctx->rows.count - 1] = value;
    return true;
}

static void handle_book_file(scan_ctx *ctx, const char *dir_rel, const char *filename,
                             const char *rel, long long file_size, long long mtime_ns, int mode) {
    const char *format = format_from_name(filename);
    if (!format) return;

    char key[1024];
    if (!mkt_path_key(rel, key, sizeof key)) {
        if (mode == MKT_SCAN_MODE_DISCOVER) record_error(ctx, rel, "Path is too long to index.");
        return;
    }

    /* Enrichment pass: only read metadata/covers for rows that need them. */
    if (mode == MKT_SCAN_MODE_ENRICH) {
        int idx = map_find(&ctx->map, &ctx->rows, key);
        if (idx < 0) return;
        mkt_book_scan_row *row = &ctx->rows.items[idx];
        if (row->hidden || row->missing) return;
        snprintf(ctx->report->current, sizeof ctx->report->current, "%s", rel);
        if (!row->metadata_checked) {
            bool need_cover = true;
            extract_metadata(ctx, row->id, rel, filename, format, need_cover);
            if (ctx->db_error != MKT_OK) return;
            row->metadata_checked = true;
            if (need_cover) row->has_cover = true;
            ctx->pending++;
            char hash[64];
            if (scan_file_content_hash(ctx, rel, hash, sizeof hash)) {
                (void)mkt_repo_books_set_content_hash(ctx->db, row->id, hash);
                snprintf(row->content_hash, sizeof row->content_hash, "%s", hash);
            }
        } else if (!row->has_cover) {
            char db_title[256] = "";
            char db_author[256] = "";
            (void)mkt_repo_books_get_cover_text(ctx->db, row->id, db_title,
                                                sizeof db_title, db_author, sizeof db_author);
            process_cover(ctx, row->id, rel, filename, format, db_title, db_author);
            row->has_cover = true;
            ctx->pending++;
            if (row->content_hash[0] == '\0') {
                char hash[64];
                if (scan_file_content_hash(ctx, rel, hash, sizeof hash)) {
                    (void)mkt_repo_books_set_content_hash(ctx->db, row->id, hash);
                    snprintf(row->content_hash, sizeof row->content_hash, "%s", hash);
                }
            }
        } else if (strcmp(row->cover_kind, "generated") == 0 && row->content_hash[0] == '\0') {
            char db_title[256] = "";
            char db_author[256] = "";
            (void)mkt_repo_books_get_cover_text(ctx->db, row->id, db_title,
                                                sizeof db_title, db_author, sizeof db_author);
            process_cover(ctx, row->id, rel, filename, format, db_title, db_author);
            ctx->pending++;
            char hash[64];
            if (scan_file_content_hash(ctx, rel, hash, sizeof hash)) {
                (void)mkt_repo_books_set_content_hash(ctx->db, row->id, hash);
                snprintf(row->content_hash, sizeof row->content_hash, "%s", hash);
            }
        } else if (row->content_hash[0] == '\0') {
            char hash[64];
            if (scan_file_content_hash(ctx, rel, hash, sizeof hash)) {
                (void)mkt_repo_books_set_content_hash(ctx->db, row->id, hash);
                snprintf(row->content_hash, sizeof row->content_hash, "%s", hash);
            }
            ctx->pending++;
        }
        {
            double now = (double)clock() / (double)CLOCKS_PER_SEC;
            if (ctx->pending % 100 == 0 || now - ctx->last_notify >= 0.1) {
                ctx->last_notify = now;
                notify_progress(ctx);
            }
        }
        if (ctx->pending >= MKT_SCAN_BATCH) flush_batch(ctx);
        return;
    }

    /* Discovery pass: insert or update rows, no metadata, no covers. */
    long long cat_id = category_id_for_dir(ctx, dir_rel);
    int idx = map_find(&ctx->map, &ctx->rows, key);

    /* Books removed from the library stay hidden. The file is left alone. */
    if (idx >= 0 && ctx->rows.items[idx].hidden) {
        if (ctx->seen) ctx->seen[idx] = true;
        return;
    }

    ctx->report->files_found++;
    snprintf(ctx->report->current, sizeof ctx->report->current, "%s", rel);

    if (idx >= 0) {
        mkt_book_scan_row *row = &ctx->rows.items[idx];
        if (ctx->seen) ctx->seen[idx] = true;
        if (row->missing || row->category_id != cat_id ||
            row->file_size != file_size || row->mtime_ns != mtime_ns) {
            if (mkt_repo_books_update_scan(ctx->db, row->id, cat_id, file_size, mtime_ns) != MKT_OK) {
                ctx->db_error = MKT_ERR_IO;
                return;
            }
            row->category_id = cat_id;
            row->file_size = file_size;
            row->mtime_ns = mtime_ns;
            row->missing = false;
            row->metadata_checked = false;
            row->has_cover = false;
            ctx->report->books_updated++;
            ctx->pending++;
        } else {
            ctx->report->books_unchanged++;
            /* cheap_cover disabled for bench */ 
        }
    } else {
        mkt_book_new book;
        memset(&book, 0, sizeof book);
        book.category_id = cat_id;
        book.filename = filename;
        book.rel_path = rel;
        book.rel_path_key = key;
        book.format = format;
        book.file_size = file_size;
        book.mtime_ns = mtime_ns;
        long long id = 0;
        if (mkt_repo_books_insert_scan(ctx->db, &book, &id) != MKT_OK) {
            ctx->db_error = MKT_ERR_IO;
            return;
        }
        mkt_book_scan_row row;
        memset(&row, 0, sizeof row);
        row.id = id;
        row.category_id = cat_id;
        row.file_size = file_size;
        row.mtime_ns = mtime_ns;
        row.missing = false;
        row.metadata_checked = false;
        row.has_cover = false;
        snprintf(row.rel_path_key, sizeof row.rel_path_key, "%s", key);
        if (ctx->rows.count == ctx->rows.cap) {
            size_t next = ctx->rows.cap ? ctx->rows.cap * 2 : 128;
            mkt_book_scan_row *items = realloc(ctx->rows.items, next * sizeof *items);
            if (!items) {
                ctx->db_error = MKT_ERR_MEMORY;
                return;
            }
            ctx->rows.items = items;
            ctx->rows.cap = next;
        }
        int new_idx = (int)ctx->rows.count;
        ctx->rows.items[ctx->rows.count++] = row;
        if (!append_seen(ctx, true) || !map_put(&ctx->map, &ctx->rows, new_idx)) {
            ctx->db_error = MKT_ERR_MEMORY;
            return;
        }
        ctx->report->books_added++;
        ctx->pending++;
        /* cheap_cover disabled: generating covers during discovery is too slow */
    }

    {
        double now = (double)clock() / (double)CLOCKS_PER_SEC;
        if (ctx->pending % 100 == 0 || now - ctx->last_notify >= 0.1) {
            ctx->last_notify = now;
            notify_progress(ctx);
        }
    }
    if (ctx->pending >= MKT_SCAN_BATCH) flush_batch(ctx);
}

#ifdef _WIN32
static bool to_wide(const char *utf8, wchar_t *out, int cap) {
    return mkt_win32_utf8_to_wide(utf8, out, cap);
}

static long long file_size_from(const WIN32_FIND_DATAW *d) {
    unsigned long long size = ((unsigned long long)d->nFileSizeHigh << 32) | d->nFileSizeLow;
    return (long long)size;
}

static long long mtime_ns_from(const FILETIME *ft) {
    unsigned long long t = ((unsigned long long)ft->dwHighDateTime << 32) | ft->dwLowDateTime;
    const unsigned long long epoch = 116444736000000000ULL;
    if (t < epoch) return 0;
    return (long long)((t - epoch) * 100ULL);
}

static void walk_dir(scan_ctx *ctx, const char *rel, int depth, int mode) {
    if (ctx->db_error != MKT_OK || ctx->cancelled) return;

    char dir_utf8[2200];
    if (rel[0] != '\0') {
        if (!mkt_path_join(ctx->root, rel, dir_utf8, sizeof dir_utf8)) {
            record_error(ctx, rel, "Folder path is too long.");
            return;
        }
    } else {
        size_t len = strlen(ctx->root);
        if (len >= sizeof dir_utf8) {
            record_error(ctx, "", "Library folder path is too long.");
            return;
        }
        memcpy(dir_utf8, ctx->root, len + 1);
    }
    for (char *p = dir_utf8; *p; p++) {
        if (*p == '/') *p = '\\';
    }
    char pattern[2300];
    int n = snprintf(pattern, sizeof pattern, "%s\\*", dir_utf8);
    if (n <= 0 || (size_t)n >= sizeof pattern) {
        record_error(ctx, rel, "Folder path is too long.");
        return;
    }
    wchar_t pattern_w[2300];
    if (!to_wide(pattern, pattern_w, (int)(sizeof pattern_w / sizeof pattern_w[0]))) {
        record_error(ctx, rel, "Folder path cannot be read.");
        return;
    }

    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(pattern_w, &data);
    if (find == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        if (e == ERROR_FILE_NOT_FOUND) return; /* empty folder */
        if (e == ERROR_ACCESS_DENIED) record_error(ctx, rel, "Folder cannot be opened (access denied).");
        else record_error(ctx, rel, "Folder cannot be read.");
        return;
    }

    do {
        if (ctx->db_error != MKT_OK || ctx->cancelled) break;
        if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;
        if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue; /* do not follow links */

        char name_utf8[1024];
        if (WideCharToMultiByte(CP_UTF8, 0, data.cFileName, -1, name_utf8,
                                (int)sizeof name_utf8, NULL, NULL) <= 0) {
            continue;
        }

        char child_rel[1100];
        if (rel[0] != '\0') {
            int cn = snprintf(child_rel, sizeof child_rel, "%s/%s", rel, name_utf8);
            if (cn <= 0 || (size_t)cn >= sizeof child_rel) {
                record_error(ctx, rel, "Item path is too long.");
                continue;
            }
        } else {
            int cn = snprintf(child_rel, sizeof child_rel, "%s", name_utf8);
            if (cn <= 0 || (size_t)cn >= sizeof child_rel) {
                record_error(ctx, "", "Item path is too long.");
                continue;
            }
        }

        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            int child_depth = depth + 1;
            if (child_depth > MKT_CATEGORY_MAX_DEPTH) {
                record_error(ctx, child_rel, "Folder deeper than 20 levels was skipped.");
                continue;
            }
            if (check_cancel(ctx)) break;
            walk_dir(ctx, child_rel, child_depth, mode);
        } else {
            if (!mkt_book_filename_supported(name_utf8)) continue;
            if (check_cancel(ctx)) break;
            handle_book_file(ctx, rel, name_utf8, child_rel,
                             file_size_from(&data), mtime_ns_from(&data.ftLastWriteTime), mode);
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);
}
#else
static void walk_dir(scan_ctx *ctx, const char *rel, int depth, int mode) {
    if (ctx->db_error != MKT_OK || ctx->cancelled) return;

    char dir_utf8[2200];
    if (rel[0] != '\0') {
        if (!mkt_path_join(ctx->root, rel, dir_utf8, sizeof dir_utf8)) {
            record_error(ctx, rel, "Folder path is too long.");
            return;
        }
    } else {
        size_t len = strlen(ctx->root);
        if (len >= sizeof dir_utf8) {
            record_error(ctx, "", "Library folder path is too long.");
            return;
        }
        memcpy(dir_utf8, ctx->root, len + 1);
    }

    DIR *d = opendir(dir_utf8);
    if (!d) {
        if (errno == ENOENT) return;
        if (errno == EACCES) record_error(ctx, rel, "Folder cannot be opened (access denied).");
        else record_error(ctx, rel, "Folder cannot be read.");
        return;
    }

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ctx->db_error != MKT_OK || ctx->cancelled) break;
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;

        char full[2200];
        int n = snprintf(full, sizeof full, "%s/%s", dir_utf8, ent->d_name);
        if (n <= 0 || (size_t)n >= sizeof full) {
            record_error(ctx, rel, "Item path is too long.");
            continue;
        }

        struct stat st;
        if (lstat(full, &st) != 0) continue;
        if (S_ISLNK(st.st_mode)) continue; /* do not follow links */

        char name_utf8[1024];
        snprintf(name_utf8, sizeof name_utf8, "%s", ent->d_name);

        char child_rel[1100];
        if (rel[0] != '\0') {
            n = snprintf(child_rel, sizeof child_rel, "%s/%s", rel, name_utf8);
            if (n <= 0 || (size_t)n >= sizeof child_rel) {
                record_error(ctx, rel, "Item path is too long.");
                continue;
            }
        } else {
            n = snprintf(child_rel, sizeof child_rel, "%s", name_utf8);
            if (n <= 0 || (size_t)n >= sizeof child_rel) {
                record_error(ctx, "", "Item path is too long.");
                continue;
            }
        }

        if (S_ISDIR(st.st_mode)) {
            int child_depth = depth + 1;
            if (child_depth > MKT_CATEGORY_MAX_DEPTH) {
                record_error(ctx, child_rel, "Folder deeper than 20 levels was skipped.");
                continue;
            }
            if (check_cancel(ctx)) break;
            walk_dir(ctx, child_rel, child_depth, mode);
        } else if (S_ISREG(st.st_mode)) {
            if (!mkt_book_filename_supported(name_utf8)) continue;
            if (check_cancel(ctx)) break;
            long long size = (long long)st.st_size;
            unsigned long long sec = 0, nsec = 0;
#if defined(__APPLE__)
            sec = (unsigned long long)st.st_mtimespec.tv_sec;
            nsec = (unsigned long long)st.st_mtimespec.tv_nsec;
#elif defined(_POSIX_C_SOURCE) && _POSIX_C_SOURCE >= 200809L
            sec = (unsigned long long)st.st_mtim.tv_sec;
            nsec = (unsigned long long)st.st_mtim.tv_nsec;
#else
            sec = (unsigned long long)st.st_mtime;
            nsec = 0;
#endif
            long long mtime_ns = (long long)(sec * 1000000000ULL + nsec);
            handle_book_file(ctx, rel, name_utf8, child_rel, size, mtime_ns, mode);
        }
    }
    closedir(d);
}
#endif

static void scan_free(scan_ctx *ctx) {
    map_free(&ctx->map);
    free(ctx->seen);
    ctx->seen = NULL;
    ctx->seen_cap = 0;
    mkt_book_scan_rows_free(&ctx->rows);
    mkt_category_list_free(&ctx->cats);
}

static mkt_error scan_discover_impl(mkt_db *db, const char *root, const mkt_scan_hooks *hooks,
                                    mkt_scan_report *out, bool reset_report) {
    if (!db || !root || !out) return MKT_ERR_PATH;
    if (reset_report) memset(out, 0, sizeof *out);

    mkt_error err = mkt_library_validate_root(root);
    if (err != MKT_OK) return err;

    err = mkt_library_refresh_categories(db, root);
    if (err != MKT_OK) return err;

    scan_ctx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.db = db;
    ctx.root = root;
    ctx.hooks = hooks;
    ctx.report = out;

    if (mkt_repo_categories_list(db, &ctx.cats) != MKT_OK ||
        mkt_repo_books_load_scan_rows(db, &ctx.rows) != MKT_OK) {
        scan_free(&ctx);
        return MKT_ERR_IO;
    }
    ctx.seen = calloc(ctx.rows.count ? ctx.rows.count : 1, sizeof *ctx.seen);
    if (!ctx.seen) {
        scan_free(&ctx);
        return MKT_ERR_MEMORY;
    }
    ctx.seen_cap = ctx.rows.count ? ctx.rows.count : 1;
    for (size_t i = 0; i < ctx.rows.count; i++) {
        if (!map_put(&ctx.map, &ctx.rows, (int)i)) {
            scan_free(&ctx);
            return MKT_ERR_MEMORY;
        }
    }

    if (mkt_repo_scan_errors_clear(db) != MKT_OK) {
        scan_free(&ctx);
        return MKT_ERR_IO;
    }
    if (mkt_db_begin(db) != MKT_OK) {
        scan_free(&ctx);
        return MKT_ERR_IO;
    }

    MKT_LOG_INFO("Discovery started: %s", root);
    notify_progress(&ctx);

    walk_dir(&ctx, "", 0, MKT_SCAN_MODE_DISCOVER);

    if (ctx.db_error != MKT_OK) {
        mkt_db_rollback(db);
        err = ctx.db_error;
        scan_free(&ctx);
        return err;
    }

    if (ctx.cancelled) {
        if (ctx.pending > 0) {
            if (mkt_db_commit(db) != MKT_OK) {
                mkt_db_rollback(db);
                scan_free(&ctx);
                return MKT_ERR_IO;
            }
            ctx.pending = 0;
            ctx.report->revision++;
        } else {
            mkt_db_rollback(db);
        }
    } else {
        for (size_t i = 0; i < ctx.rows.count; i++) {
            if (ctx.db_error != MKT_OK) break;
            if (ctx.seen[i]) continue;
            if (ctx.rows.items[i].hidden) {
                if (mkt_repo_books_delete(db, ctx.rows.items[i].id) != MKT_OK) {
                    ctx.db_error = MKT_ERR_IO;
                    break;
                }
                ctx.pending++;
                if (ctx.pending >= MKT_SCAN_BATCH && !flush_batch(&ctx)) break;
                continue;
            }
            out->books_missing++;
            if (!ctx.rows.items[i].missing) {
                if (mkt_repo_books_mark_missing(db, ctx.rows.items[i].id) != MKT_OK) {
                    ctx.db_error = MKT_ERR_IO;
                    break;
                }
                ctx.rows.items[i].missing = true;
                ctx.pending++;
                if (ctx.pending >= MKT_SCAN_BATCH && !flush_batch(&ctx)) break;
            }
        }
        if (ctx.db_error != MKT_OK) {
            mkt_db_rollback(db);
            scan_free(&ctx);
            return ctx.db_error;
        }
        if (ctx.pending > 0) {
            if (mkt_db_commit(db) != MKT_OK) {
                mkt_db_rollback(db);
                scan_free(&ctx);
                return MKT_ERR_IO;
            }
            ctx.report->revision++;
        } else {
            mkt_db_rollback(db);
        }
        out->cancelled = false;
    }
    out->cancelled = ctx.cancelled;
    notify_progress(&ctx);
    MKT_LOG_INFO("Discovery finished: %d found, %d new, %d changed, %d missing, %d errors%s",
                 (int)out->files_found, (int)out->books_added, (int)out->books_updated,
                 (int)out->books_missing, (int)out->errors,
                 out->cancelled ? " (cancelled)" : "");
    scan_free(&ctx);
    return MKT_OK;
}

static mkt_error scan_enrich_impl(mkt_db *db, const char *root, const mkt_scan_hooks *hooks,
                                  mkt_scan_report *out, bool reset_report) {
    if (!db || !root || !out) return MKT_ERR_PATH;
    if (reset_report) memset(out, 0, sizeof *out);

    mkt_error err = mkt_library_validate_root(root);
    if (err != MKT_OK) return err;

    scan_ctx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.db = db;
    ctx.root = root;
    ctx.hooks = hooks;
    ctx.report = out;

    if (mkt_repo_books_load_scan_rows(db, &ctx.rows) != MKT_OK) {
        scan_free(&ctx);
        return MKT_ERR_IO;
    }
    /* Skip enrichment entirely when nothing needs it. */
    {
        bool need = false;
        for (size_t i = 0; i < ctx.rows.count; i++) {
            if (!ctx.rows.items[i].missing && !ctx.rows.items[i].hidden &&
                (!ctx.rows.items[i].metadata_checked || !ctx.rows.items[i].has_cover ||
                 strcmp(ctx.rows.items[i].cover_kind, "generated") == 0 ||
                 ctx.rows.items[i].content_hash[0] == '\0')) {
                need = true;
                break;
            }
        }
        if (!need) {
            scan_free(&ctx);
            if (reset_report) memset(out, 0, sizeof *out);
            notify_progress(&ctx);
            MKT_LOG_INFO("Enrichment skipped: nothing to do");
            return MKT_OK;
        }
    }
    ctx.seen = calloc(ctx.rows.count ? ctx.rows.count : 1, sizeof *ctx.seen);
    if (!ctx.seen) {
        scan_free(&ctx);
        return MKT_ERR_MEMORY;
    }
    ctx.seen_cap = ctx.rows.count ? ctx.rows.count : 1;
    for (size_t i = 0; i < ctx.rows.count; i++) {
        if (!map_put(&ctx.map, &ctx.rows, (int)i)) {
            scan_free(&ctx);
            return MKT_ERR_MEMORY;
        }
    }

    if (mkt_db_begin(db) != MKT_OK) {
        scan_free(&ctx);
        return MKT_ERR_IO;
    }

    MKT_LOG_INFO("Enrichment started: %s", root);
    notify_progress(&ctx);

    walk_dir(&ctx, "", 0, MKT_SCAN_MODE_ENRICH);

    if (ctx.db_error != MKT_OK) {
        mkt_db_rollback(db);
        err = ctx.db_error;
        scan_free(&ctx);
        return err;
    }
    if (ctx.pending > 0) {
        if (mkt_db_commit(db) != MKT_OK) {
            mkt_db_rollback(db);
            scan_free(&ctx);
            return MKT_ERR_IO;
        }
                    ctx.report->revision++;
        } else {
            mkt_db_rollback(db);
        }
        out->cancelled = out->cancelled || ctx.cancelled;
    notify_progress(&ctx);
    MKT_LOG_INFO("Enrichment finished: %d metadata, %d errors%s",
                 (int)out->metadata_read, (int)out->errors,
                 out->cancelled ? " (cancelled)" : "");
    scan_free(&ctx);
    return MKT_OK;
}

mkt_error mkt_scan_discover(mkt_db *db, const char *root, const mkt_scan_hooks *hooks,
                            mkt_scan_report *out) {
    return scan_discover_impl(db, root, hooks, out, true);
}

mkt_error mkt_scan_enrich(mkt_db *db, const char *root, const mkt_scan_hooks *hooks,
                          mkt_scan_report *out) {
    return scan_enrich_impl(db, root, hooks, out, true);
}

mkt_error mkt_scan_library(mkt_db *db, const char *root, const mkt_scan_hooks *hooks,
                           mkt_scan_report *out) {
    if (!db || !root || !out) return MKT_ERR_PATH;
    mkt_error err = scan_discover_impl(db, root, hooks, out, true);
    if (err != MKT_OK) return err;
    if (out->cancelled) return MKT_OK;
    mkt_error err2 = scan_enrich_impl(db, root, hooks, out, false);
    if (err2 != MKT_OK) return err2;
    return MKT_OK;
}

/* end */
