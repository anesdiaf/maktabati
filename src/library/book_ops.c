#include "library/book_ops.h"

#include "app/log.h"
#include "library/category_fs.h"
#include "library/library_root.h"
#include "platform/win_path.h"

#include <stdio.h>
#include <string.h>
#include <wchar.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static bool join_rel_path(const char *root, const char *rel, char *out, size_t cap) {
    if (!root || !rel || rel[0] == '\0') return false;
    int n = snprintf(out, cap, "%s/%s", root, rel);
    return n > 0 && (size_t)n < cap;
}

mkt_error mkt_book_relocate(const char *root, const char *source_rel,
                            const char *dest_rel, mkt_import_mode mode,
                            mkt_import_conflict conflict,
                            mkt_import_result *out) {
    if (!root || !source_rel || source_rel[0] == '\0') return MKT_ERR_PATH;
    if (mkt_category_relpath_valid(source_rel, NULL) != MKT_OK) return MKT_ERR_PATH;
    if (dest_rel && dest_rel[0] != '\0') {
        mkt_error derr = mkt_category_relpath_valid(dest_rel, NULL);
        if (derr != MKT_OK) return derr;
    } else {
        dest_rel = NULL;
    }
    mkt_error err = mkt_library_validate_root(root);
    if (err != MKT_OK) return err;
    char source_full[2200];
    if (!join_rel_path(root, source_rel, source_full, sizeof source_full)) return MKT_ERR_PATH;
    return mkt_import_file(root, dest_rel, source_full, mode, conflict, out);
}

#ifdef _WIN32
static bool to_wide_path(const char *utf8, wchar_t *out, int cap) {
    return mkt_win32_utf8_to_wide(utf8, out, cap);
}

static mkt_error map_file_error(DWORD e) {
    switch (e) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
        return MKT_ERR_NOT_FOUND;
    case ERROR_ACCESS_DENIED:
    case ERROR_SHARING_VIOLATION:
    case ERROR_LOCK_VIOLATION:
        return MKT_ERR_PERMISSION;
    default:
        return MKT_ERR_IO;
    }
}
#endif

mkt_error mkt_book_delete_file(const char *root, const char *rel_path) {
    if (!root || !rel_path || rel_path[0] == '\0') return MKT_ERR_PATH;
    if (mkt_category_relpath_valid(rel_path, NULL) != MKT_OK) return MKT_ERR_PATH;
    mkt_error err = mkt_library_validate_root(root);
    if (err != MKT_OK) return err;
#ifdef _WIN32
    char full[2200];
    if (!join_rel_path(root, rel_path, full, sizeof full)) return MKT_ERR_PATH;
    for (char *p = full; *p; p++) {
        if (*p == '/') *p = '\\';
    }
    wchar_t full_w[2200];
    if (!to_wide_path(full, full_w, (int)(sizeof full_w / sizeof full_w[0]))) {
        return MKT_ERR_PATH;
    }
    DWORD attrs = GetFileAttributesW(full_w);
    if (attrs == INVALID_FILE_ATTRIBUTES) return map_file_error(GetLastError());
    if (attrs & FILE_ATTRIBUTE_DIRECTORY) return MKT_ERR_PATH;
    if (attrs & FILE_ATTRIBUTE_READONLY) {
        /* Replace the read-only bit only for a confirmed delete. */
        SetFileAttributesW(full_w, attrs & ~(DWORD)FILE_ATTRIBUTE_READONLY);
    }
    if (!DeleteFileW(full_w)) return map_file_error(GetLastError());
    MKT_LOG_INFO("Deleted book file %s", rel_path);
    return MKT_OK;
#else
    (void)rel_path;
    return MKT_ERR_UNSUPPORTED;
#endif
}

mkt_error mkt_book_file_info(const char *root, const char *rel_path,
                             long long *file_size_out, long long *mtime_ns_out) {
    if (file_size_out) *file_size_out = 0;
    if (mtime_ns_out) *mtime_ns_out = 0;
    if (!root || !rel_path || rel_path[0] == '\0') return MKT_ERR_PATH;
    if (mkt_category_relpath_valid(rel_path, NULL) != MKT_OK) return MKT_ERR_PATH;
#ifdef _WIN32
    char full[2200];
    if (!join_rel_path(root, rel_path, full, sizeof full)) return MKT_ERR_PATH;
    for (char *p = full; *p; p++) {
        if (*p == '/') *p = '\\';
    }
    wchar_t full_w[2200];
    if (!to_wide_path(full, full_w, (int)(sizeof full_w / sizeof full_w[0]))) {
        return MKT_ERR_PATH;
    }
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExW(full_w, GetFileExInfoStandard, &data)) {
        return map_file_error(GetLastError());
    }
    if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return MKT_ERR_PATH;
    if (file_size_out) {
        unsigned long long size = ((unsigned long long)data.nFileSizeHigh << 32) |
                                  data.nFileSizeLow;
        *file_size_out = (long long)size;
    }
    if (mtime_ns_out) {
        unsigned long long t = ((unsigned long long)data.ftLastWriteTime.dwHighDateTime << 32) |
                               data.ftLastWriteTime.dwLowDateTime;
        const unsigned long long epoch = 116444736000000000ULL;
        *mtime_ns_out = t < epoch ? 0 : (long long)((t - epoch) * 100ULL);
    }
    return MKT_OK;
#else
    (void)root;
    (void)rel_path;
    return MKT_ERR_UNSUPPORTED;
#endif
}
