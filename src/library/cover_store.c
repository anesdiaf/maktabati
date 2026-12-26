#include "library/cover_store.h"

#include "app/log.h"
#include "metadata/cover.h"
#include "metadata/cover_gen.h"
#include "metadata/image_util.h"
#include "platform/data_dir.h"
#include "storage/repo_books.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static FILE *cover_fopen_write(const char *utf8_path) {
#ifdef _WIN32
    wchar_t wide[1400];
    if (MultiByteToWideChar(CP_UTF8, 0, utf8_path, -1, wide,
                            (int)(sizeof wide / sizeof wide[0])) <= 0) {
        return NULL;
    }
    return _wfopen(wide, L"wb");
#else
    return fopen(utf8_path, "wb");
#endif
}

static FILE *cover_fopen_read(const char *utf8_path) {
#ifdef _WIN32
    wchar_t wide[1400];
    if (MultiByteToWideChar(CP_UTF8, 0, utf8_path, -1, wide,
                            (int)(sizeof wide / sizeof wide[0])) <= 0) {
        return NULL;
    }
    return _wfopen(wide, L"rb");
#else
    return fopen(utf8_path, "rb");
#endif
}

static void cover_file_remove(const char *utf8_path) {
#ifdef _WIN32
    wchar_t wide[1400];
    if (MultiByteToWideChar(CP_UTF8, 0, utf8_path, -1, wide,
                            (int)(sizeof wide / sizeof wide[0])) > 0) {
        DeleteFileW(wide);
    }
#else
    remove(utf8_path);
#endif
}

bool mkt_cover_store_abs(const char *rel_path, char *out, size_t cap) {
    if (!rel_path || !rel_path[0] || !out || cap == 0) return false;
    char dir[1024];
    if (!mkt_data_dir(dir, sizeof dir)) return false;
    return mkt_path_join(dir, rel_path, out, cap);
}

bool mkt_cover_store_thumb_abs(long long book_id, char *out, size_t cap) {
    char rel[64];
    snprintf(rel, sizeof rel, "thumbs/book-%lld.jpg", book_id);
    return mkt_cover_store_abs(rel, out, cap);
}

static bool ensure_cache_dir(const char *sub) {
    char dir[1024];
    if (!mkt_data_dir(dir, sizeof dir)) return false;
    (void)mkt_dir_create(dir);
    char full[1100];
    if (!mkt_path_join(dir, sub, full, sizeof full)) return false;
    return mkt_dir_create(full);
}

bool mkt_cover_store_save(long long book_id, const mkt_cover_image *img,
                          char *rel_out, size_t rel_cap) {
    if (!img || !img->data || img->size == 0 || !img->ext[0]) return false;
    if (strcmp(img->ext, "jpg") != 0 && strcmp(img->ext, "png") != 0) return false;
    if (!ensure_cache_dir("covers") || !ensure_cache_dir("thumbs")) return false;

    char rel[260];
    snprintf(rel, sizeof rel, "covers/book-%lld.%s", book_id, img->ext);
    char abs_cover[1400];
    if (!mkt_cover_store_abs(rel, abs_cover, sizeof abs_cover)) return false;

    /* Remove a previous cover that used the other extension. */
    static const char *const exts[] = { "jpg", "png" };
    for (size_t i = 0; i < 2; i++) {
        if (strcmp(exts[i], img->ext) == 0) continue;
        char old_rel[260];
        snprintf(old_rel, sizeof old_rel, "covers/book-%lld.%s", book_id, exts[i]);
        char old_abs[1400];
        if (mkt_cover_store_abs(old_rel, old_abs, sizeof old_abs)) cover_file_remove(old_abs);
    }

    FILE *f = cover_fopen_write(abs_cover);
    if (!f) return false;
    size_t written = fwrite(img->data, 1, img->size, f);
    int closed = fclose(f);
    if (written != img->size || closed != 0) {
        cover_file_remove(abs_cover);
        return false;
    }

    char abs_thumb[1400];
    if (mkt_cover_store_thumb_abs(book_id, abs_thumb, sizeof abs_thumb)) {
        if (!mkt_image_write_thumbnail(img->data, img->size, abs_thumb,
                                       MKT_COVER_THUMB_W, MKT_COVER_THUMB_H)) {
            MKT_LOG_WARN("Cover thumbnail could not be written for book %lld", book_id);
        }
    }
    if (rel_out && rel_cap) snprintf(rel_out, rel_cap, "%s", rel);
    return true;
}

void mkt_cover_store_remove(long long book_id) {
    static const char *const exts[] = { "jpg", "png" };
    for (size_t i = 0; i < 2; i++) {
        char rel[260];
        snprintf(rel, sizeof rel, "covers/book-%lld.%s", book_id, exts[i]);
        char abs[1400];
        if (mkt_cover_store_abs(rel, abs, sizeof abs)) cover_file_remove(abs);
    }
    char thumb[1400];
    if (mkt_cover_store_thumb_abs(book_id, thumb, sizeof thumb)) cover_file_remove(thumb);
}

static const char *base_nof_ext(const char *path, char *out, size_t cap) {
    out[0] = '\0';
    if (!path) return out;
    const char *slash = strrchr(path, '/');
    const char *back = strrchr(path, '\\');
    const char *name = path;
    if (slash && slash + 1 > name) name = slash + 1;
    if (back && back + 1 > name) name = back + 1;
    size_t len = strlen(name);
    const char *dot = strrchr(name, '.');
    if (dot && dot > name) len = (size_t)(dot - name);
    if (len >= cap) len = cap - 1;
    memcpy(out, name, len);
    out[len] = '\0';
    return out;
}

mkt_error mkt_cover_store_process(mkt_db *db, long long book_id, const char *doc_path,
                                  const char *format, const char *title, const char *author) {
    if (!db || !doc_path || !format) return MKT_ERR_PATH;

    char current_path[260], current_kind[16];
    if (mkt_repo_books_get_cover(db, book_id, current_path, sizeof current_path,
                                 current_kind, sizeof current_kind) == MKT_OK) {
        if (strcmp(current_kind, "custom") == 0) return MKT_OK;
    }

    mkt_cover_image img;
    memset(&img, 0, sizeof img);
    const char *kind = "extracted";
    mkt_error err = mkt_cover_extract(doc_path, format, &img);
    if (err != MKT_OK) {
        char fallback[256];
        const char *use_title = title;
        if (!use_title || !use_title[0]) {
            use_title = base_nof_ext(doc_path, fallback, sizeof fallback);
        }
        if (!mkt_cover_generate(use_title, author, &img)) {
            MKT_LOG_WARN("Generated cover failed for book %lld", book_id);
            return MKT_ERR_IO;
        }
        kind = "generated";
    }

    char rel[260];
    bool saved = mkt_cover_store_save(book_id, &img, rel, sizeof rel);
    mkt_cover_image_free(&img);
    if (!saved) {
        MKT_LOG_WARN("Cover could not be saved for book %lld", book_id);
        return MKT_ERR_IO;
    }
    return mkt_repo_books_set_cover(db, book_id, rel, kind);
}

mkt_error mkt_book_set_custom_cover(mkt_db *db, long long book_id, const char *image_path) {
    if (!db || book_id <= 0 || !image_path || !image_path[0]) return MKT_ERR_PATH;
    FILE *f = cover_fopen_read(image_path);
    if (!f) return MKT_ERR_IO;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return MKT_ERR_IO;
    }
    long len = ftell(f);
    if (len <= 0 || (unsigned long)len > MKT_COVER_MAX_BYTES) {
        fclose(f);
        return MKT_ERR_UNSUPPORTED;
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return MKT_ERR_IO;
    }
    unsigned char *data = malloc((size_t)len);
    if (!data) {
        fclose(f);
        return MKT_ERR_MEMORY;
    }
    size_t got = fread(data, 1, (size_t)len, f);
    fclose(f);
    if (got != (size_t)len) {
        free(data);
        return MKT_ERR_IO;
    }
    mkt_cover_image img;
    memset(&img, 0, sizeof img);
    if (!mkt_cover_adopt(&img, data, got)) return MKT_ERR_UNSUPPORTED;

    char rel[260];
    bool saved = mkt_cover_store_save(book_id, &img, rel, sizeof rel);
    mkt_cover_image_free(&img);
    if (!saved) return MKT_ERR_IO;
    return mkt_repo_books_set_cover(db, book_id, rel, "custom");
}
