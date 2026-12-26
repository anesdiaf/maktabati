#include "library/importer.h"

#include "app/log.h"
#include "library/category_fs.h"
#include "library/library_root.h"
#include "platform/win_path.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static const char *base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    const char *back = strrchr(path, '\\');
    const char *cut = slash;
    if (back && (!cut || back > cut)) cut = back;
    return cut ? cut + 1 : path;
}

static bool to_wide_path(const char *utf8, wchar_t *out, int cap) {
#ifdef _WIN32
    return mkt_win32_utf8_to_wide(utf8, out, cap);
#else
    (void)utf8;
    (void)out;
    (void)cap;
    return false;
#endif
}

/* Build the wide path of root + rel (rel uses '/'; empty means root). */
static bool join_wide(const char *root, const char *rel, wchar_t *out, int cap) {
    char joined[2200];
    if (rel && rel[0] != '\0') {
        int n = snprintf(joined, sizeof joined, "%s/%s", root, rel);
        if (n <= 0 || (size_t)n >= sizeof joined) return false;
    } else {
        size_t len = strlen(root);
        if (len >= sizeof joined) return false;
        memcpy(joined, root, len + 1);
    }
    for (char *p = joined; *p; p++) {
        if (*p == '/') *p = '\\';
    }
    return to_wide_path(joined, out, cap);
}

#ifdef _WIN32
static mkt_error map_copy_error(DWORD e) {
    switch (e) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
        return MKT_ERR_NOT_FOUND;
    case ERROR_ACCESS_DENIED:
    case ERROR_SHARING_VIOLATION:
        return MKT_ERR_PERMISSION;
    default:
        return MKT_ERR_IO;
    }
}

/* Build "stem (n).ext" for n >= 2, else the original name. */
static bool candidate_name(const char *filename, int n, char *out, size_t cap) {
    if (n <= 1) {
        int len = snprintf(out, cap, "%s", filename);
        return len > 0 && (size_t)len < cap;
    }
    const char *dot = strrchr(filename, '.');
    if (!dot) {
        int len = snprintf(out, cap, "%s (%d)", filename, n);
        return len > 0 && (size_t)len < cap;
    }
    size_t stem_len = (size_t)(dot - filename);
    char stem[256];
    if (stem_len >= sizeof stem) return false;
    memcpy(stem, filename, stem_len);
    stem[stem_len] = '\0';
    int len = snprintf(out, cap, "%s (%d)%s", stem, n, dot);
    return len > 0 && (size_t)len < cap;
}

/* Copy the whole source stream into an open destination handle. */
static mkt_error copy_stream(HANDLE src, HANDLE dst) {
    unsigned char *buffer = malloc(64 * 1024);
    if (!buffer) return MKT_ERR_MEMORY;
    mkt_error err = MKT_OK;
    for (;;) {
        DWORD read = 0;
        if (!ReadFile(src, buffer, 64 * 1024, &read, NULL)) {
            err = MKT_ERR_IO;
            break;
        }
        if (read == 0) break;
        DWORD written_total = 0;
        while (written_total < read) {
            DWORD written = 0;
            if (!WriteFile(dst, buffer + written_total, read - written_total, &written, NULL) ||
                written == 0) {
                err = MKT_ERR_IO;
                break;
            }
            written_total += written;
        }
        if (err != MKT_OK) break;
    }
    free(buffer);
    if (err != MKT_OK) return err;
    if (!FlushFileBuffers(dst)) return map_copy_error(GetLastError());
    return MKT_OK;
}

/* Copy source to a new file dest_w, failing when dest_w already exists. */
static mkt_error copy_to_new_file(const wchar_t *source_w, const wchar_t *dest_w) {
    HANDLE src = CreateFileW(source_w, GENERIC_READ, FILE_SHARE_READ, NULL,
                             OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (src == INVALID_HANDLE_VALUE) return map_copy_error(GetLastError());

    HANDLE dst = CreateFileW(dest_w, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                             FILE_ATTRIBUTE_NORMAL, NULL);
    if (dst == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        CloseHandle(src);
        if (e == ERROR_FILE_EXISTS || e == ERROR_ALREADY_EXISTS) return MKT_ERR_EXISTS;
        return map_copy_error(e);
    }

    mkt_error err = copy_stream(src, dst);
    CloseHandle(src);
    if (err != MKT_OK) {
        CloseHandle(dst);
        DeleteFileW(dest_w);
        return err;
    }
    if (!CloseHandle(dst)) {
        DeleteFileW(dest_w);
        return MKT_ERR_IO;
    }
    return MKT_OK;
}

/* Copy source over dest_w through a temporary file in the same folder, then
 * replace the destination. The old destination stays whole on any failure. */
static mkt_error copy_replace_file(const wchar_t *source_w, const wchar_t *dest_dir_w,
                                   const wchar_t *dest_w) {
    HANDLE src = CreateFileW(source_w, GENERIC_READ, FILE_SHARE_READ, NULL,
                             OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (src == INVALID_HANDLE_VALUE) return map_copy_error(GetLastError());

    wchar_t tmp_w[2400];
    HANDLE tmp = INVALID_HANDLE_VALUE;
    for (int attempt = 0; attempt < 100; attempt++) {
        int n = swprintf(tmp_w, sizeof tmp_w / sizeof tmp_w[0],
                         L"%ls\\.mkt-import-%lu-%d.tmp", dest_dir_w,
                         (unsigned long)GetCurrentProcessId(), attempt);
        if (n <= 0) {
            CloseHandle(src);
            return MKT_ERR_PATH;
        }
        tmp = CreateFileW(tmp_w, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                          FILE_ATTRIBUTE_NORMAL, NULL);
        if (tmp != INVALID_HANDLE_VALUE) break;
        DWORD e = GetLastError();
        if (e != ERROR_FILE_EXISTS && e != ERROR_ALREADY_EXISTS) {
            CloseHandle(src);
            return map_copy_error(e);
        }
    }
    if (tmp == INVALID_HANDLE_VALUE) {
        CloseHandle(src);
        return MKT_ERR_EXISTS;
    }

    mkt_error err = copy_stream(src, tmp);
    CloseHandle(src);
    if (err != MKT_OK) {
        CloseHandle(tmp);
        DeleteFileW(tmp_w);
        return err;
    }
    if (!CloseHandle(tmp)) {
        DeleteFileW(tmp_w);
        return MKT_ERR_IO;
    }
    if (!MoveFileExW(tmp_w, dest_w, MOVEFILE_REPLACE_EXISTING)) {
        DWORD e = GetLastError();
        DeleteFileW(tmp_w);
        return map_copy_error(e);
    }
    return MKT_OK;
}

static bool same_file_path_w(const wchar_t *a, const wchar_t *b) {
    wchar_t fa[2400], fb[2400];
    DWORD na = GetFullPathNameW(a, (DWORD)(sizeof fa / sizeof fa[0]), fa, NULL);
    DWORD nb = GetFullPathNameW(b, (DWORD)(sizeof fb / sizeof fb[0]), fb, NULL);
    if (na == 0 || nb == 0 ||
        na >= sizeof fa / sizeof fa[0] || nb >= sizeof fb / sizeof fb[0]) {
        return false;
    }
    return _wcsicmp(fa, fb) == 0;
}
#endif

bool mkt_import_dest_exists(const char *root, const char *dest_rel,
                            const char *source_path) {
#ifdef _WIN32
    if (!root || !source_path) return false;
    if (dest_rel && dest_rel[0] != '\0' &&
        mkt_category_relpath_valid(dest_rel, NULL) != MKT_OK) {
        return false;
    }
    const char *filename = base_name(source_path);
    if (filename[0] == '\0') return false;
    wchar_t dest_dir_w[2200];
    if (!join_wide(root, (dest_rel && dest_rel[0]) ? dest_rel : "", dest_dir_w,
                   (int)(sizeof dest_dir_w / sizeof dest_dir_w[0]))) {
        return false;
    }
    DWORD dir_attrs = GetFileAttributesW(dest_dir_w);
    if (dir_attrs == INVALID_FILE_ATTRIBUTES || !(dir_attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        return false;
    }
    wchar_t name_w[256];
    if (!to_wide_path(filename, name_w, 256)) return false;
    wchar_t dest_w[2400];
    int wn = swprintf(dest_w, sizeof dest_w / sizeof dest_w[0], L"%ls\\%ls",
                      dest_dir_w, name_w);
    if (wn <= 0) return false;
    DWORD attrs = GetFileAttributesW(dest_w);
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
#else
    (void)root;
    (void)dest_rel;
    (void)source_path;
    return false;
#endif
}

mkt_error mkt_import_file(const char *root, const char *dest_rel,
                          const char *source_path, mkt_import_mode mode,
                          mkt_import_conflict conflict, mkt_import_result *out) {
    if (out) memset(out, 0, sizeof *out);
    if (conflict == MKT_IMPORT_SKIP) return MKT_ERR_UNSUPPORTED;
    if (!root || !source_path || source_path[0] == '\0') return MKT_ERR_PATH;
    if (dest_rel && dest_rel[0] != '\0') {
        mkt_error derr = mkt_category_relpath_valid(dest_rel, NULL);
        if (derr != MKT_OK) return derr;
    } else {
        dest_rel = NULL;
    }

    mkt_error err = mkt_library_validate_root(root);
    if (err != MKT_OK) return err;
    if (dest_rel && !mkt_category_fs_exists(root, dest_rel)) return MKT_ERR_NOT_FOUND;

    const char *filename = base_name(source_path);
    if (filename[0] == '\0' || !mkt_book_filename_supported(filename)) {
        return MKT_ERR_UNSUPPORTED;
    }
    if (!mkt_category_name_valid(filename)) return MKT_ERR_PATH;

#ifdef _WIN32
    wchar_t source_w[2200];
    if (!to_wide_path(source_path, source_w, (int)(sizeof source_w / sizeof source_w[0]))) {
        return MKT_ERR_PATH;
    }
    DWORD attrs = GetFileAttributesW(source_w);
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        DWORD e = GetLastError();
        return (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND)
            ? MKT_ERR_NOT_FOUND : MKT_ERR_PERMISSION;
    }
    if (attrs & FILE_ATTRIBUTE_DIRECTORY) return MKT_ERR_PATH;

    wchar_t dest_dir_w[2200];
    if (!join_wide(root, dest_rel ? dest_rel : "", dest_dir_w,
                   (int)(sizeof dest_dir_w / sizeof dest_dir_w[0]))) {
        return MKT_ERR_PATH;
    }
    DWORD dir_attrs = GetFileAttributesW(dest_dir_w);
    if (dir_attrs == INVALID_FILE_ATTRIBUTES) return MKT_ERR_NOT_FOUND;
    if (!(dir_attrs & FILE_ATTRIBUTE_DIRECTORY)) return MKT_ERR_PATH;

    char chosen[256] = "";
    bool skip_delete = false;
    if (conflict == MKT_IMPORT_OVERWRITE) {
        wchar_t name_w[256];
        if (!to_wide_path(filename, name_w, 256)) return MKT_ERR_PATH;
        wchar_t dest_w[2400];
        int wn = swprintf(dest_w, sizeof dest_w / sizeof dest_w[0], L"%ls\\%ls",
                          dest_dir_w, name_w);
        if (wn <= 0) return MKT_ERR_PATH;
        DWORD dest_attrs = GetFileAttributesW(dest_w);
        bool exists = dest_attrs != INVALID_FILE_ATTRIBUTES;
        if (exists && (dest_attrs & FILE_ATTRIBUTE_DIRECTORY)) return MKT_ERR_EXISTS;
        bool same = exists && same_file_path_w(source_w, dest_w);
        if (!same) {
            err = copy_replace_file(source_w, dest_dir_w, dest_w);
            if (err != MKT_OK) return err;
        } else {
            skip_delete = true;
        }
        snprintf(chosen, sizeof chosen, "%s", filename);
    } else {
        wchar_t dest_w[2400];
        bool placed = false;
        for (int attempt = 1; attempt <= 9999; attempt++) {
            char candidate[256];
            if (!candidate_name(filename, attempt, candidate, sizeof candidate)) {
                return MKT_ERR_PATH;
            }
            wchar_t candidate_w[256];
            if (!to_wide_path(candidate, candidate_w, 256)) continue;
            int wn = swprintf(dest_w, sizeof dest_w / sizeof dest_w[0], L"%ls\\%ls",
                              dest_dir_w, candidate_w);
            if (wn <= 0) return MKT_ERR_PATH;
            err = copy_to_new_file(source_w, dest_w);
            if (err == MKT_ERR_EXISTS) continue;
            if (err != MKT_OK) return err;
            snprintf(chosen, sizeof chosen, "%s", candidate);
            placed = true;
            break;
        }
        if (!placed) return MKT_ERR_EXISTS;
    }

    if (mode == MKT_IMPORT_MOVE && !skip_delete) {
        if (!DeleteFileW(source_w)) {
            DWORD e = GetLastError();
            MKT_LOG_WARN("Imported copy of %s, but cannot remove original: error %lu",
                         source_path, (unsigned long)e);
            return map_copy_error(e) == MKT_ERR_PERMISSION ? MKT_ERR_PERMISSION : MKT_ERR_IO;
        }
    }

    if (out) {
        snprintf(out->dest_filename, sizeof out->dest_filename, "%s", chosen);
        if (dest_rel) {
            snprintf(out->dest_rel_path, sizeof out->dest_rel_path, "%s/%s", dest_rel, chosen);
        } else {
            snprintf(out->dest_rel_path, sizeof out->dest_rel_path, "%s", chosen);
        }
        out->renamed = strcmp(chosen, filename) != 0;
    }
    MKT_LOG_INFO("Imported %s -> %s (%s)", source_path, out ? out->dest_rel_path : "",
                 mode == MKT_IMPORT_MOVE ? "move" : "copy");
    return MKT_OK;
#else
    (void)filename;
    (void)mode;
    (void)conflict;
    return MKT_ERR_UNSUPPORTED;
#endif
}
