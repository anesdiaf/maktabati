#include "library/category_fs.h"

#include "app/log.h"
#include "platform/data_dir.h"
#include "platform/win_path.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#ifndef _WIN32
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

void mkt_relpath_list_free(mkt_relpath_list *list) {
    if (!list) return;
    for (size_t i = 0; i < list->count; i++) free(list->items[i]);
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static bool list_push(mkt_relpath_list *list, const char *path) {
    if (list->count == list->cap) {
        size_t next = list->cap ? list->cap * 2 : 32;
        char **items = realloc(list->items, next * sizeof *items);
        if (!items) return false;
        list->items = items;
        list->cap = next;
    }
    size_t len = strlen(path);
    char *copy = malloc(len + 1);
    if (!copy) return false;
    memcpy(copy, path, len + 1);
    list->items[list->count++] = copy;
    return true;
}

static int compare_paths(const void *a, const void *b) {
    const char *pa = *(const char *const *)a;
    const char *pb = *(const char *const *)b;
    return strcmp(pa, pb);
}

static bool is_reserved_windows_name(const char *name) {
    static const char *const reserved[] = {
        "CON", "PRN", "AUX", "NUL",
        "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
        "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"
    };
    char base[32];
    size_t n = 0;
    while (name[n] && name[n] != '.' && n < sizeof base - 1) {
        char c = name[n];
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        base[n] = c;
        n++;
    }
    base[n] = '\0';
    for (size_t i = 0; i < sizeof reserved / sizeof reserved[0]; i++) {
        if (strcmp(base, reserved[i]) == 0) return true;
    }
    return false;
}

bool mkt_category_name_valid(const char *name) {
    if (!name) return false;
    size_t len = strlen(name);
    if (len == 0 || len > 240) return false;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return false;
    if (name[len - 1] == ' ' || name[len - 1] == '.') return false;
    /* Reject a leading space? Windows allows it, but it confuses users. */
    if (name[0] == ' ') return false;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c < 0x20 || c == 0x7f) return false;
        switch (c) {
        case '/': case '\\': case ':': case '*': case '?': case '"':
        case '<': case '>': case '|':
            return false;
        default:
            break;
        }
    }
    return !is_reserved_windows_name(name);
}

mkt_error mkt_category_relpath_valid(const char *rel_path, int *depth_out) {
    if (!rel_path || rel_path[0] == '\0') return MKT_ERR_PATH;
    if (rel_path[0] == '/' || rel_path[0] == '\\') return MKT_ERR_PATH;
    size_t len = strlen(rel_path);
    if (rel_path[len - 1] == '/' || rel_path[len - 1] == '\\') return MKT_ERR_PATH;

    int depth = 0;
    const char *start = rel_path;
    while (*start) {
        const char *slash = strchr(start, '/');
        size_t part_len = slash ? (size_t)(slash - start) : strlen(start);
        if (part_len == 0 || part_len >= 256) return MKT_ERR_PATH;
        char part[256];
        memcpy(part, start, part_len);
        part[part_len] = '\0';
        if (!mkt_category_name_valid(part)) return MKT_ERR_PATH;
        depth++;
        if (!slash) break;
        start = slash + 1;
    }
    if (depth == 0) return MKT_ERR_PATH;
    if (depth > MKT_CATEGORY_MAX_DEPTH) return MKT_ERR_DEPTH;
    if (depth_out) *depth_out = depth;
    return MKT_OK;
}

#ifdef _WIN32
static bool to_wide_path(const char *utf8, wchar_t *out, int cap) {
    return mkt_win32_utf8_to_wide(utf8, out, cap);
}

/* Build the full wide path root + rel (rel uses '/'). */
static bool full_wide_path(const char *root, const char *rel, wchar_t *out, int cap) {
    char joined[2200];
    if (rel && rel[0] != '\0') {
        if (!mkt_path_join(root, rel, joined, sizeof joined)) return false;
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

static bool list_recursive(const char *root, const char *rel, int depth, mkt_relpath_list *out) {
    char dir_utf8[2200];
    if (rel[0] != '\0') {
        if (!mkt_path_join(root, rel, dir_utf8, sizeof dir_utf8)) return false;
    } else {
        size_t len = strlen(root);
        if (len >= sizeof dir_utf8) return false;
        memcpy(dir_utf8, root, len + 1);
    }
    for (char *p = dir_utf8; *p; p++) {
        if (*p == '/') *p = '\\';
    }
    char pattern[2300];
    int n = snprintf(pattern, sizeof pattern, "%s\\*", dir_utf8);
    if (n <= 0 || (size_t)n >= sizeof pattern) return false;

    wchar_t pattern_w[2300];
    if (!to_wide_path(pattern, pattern_w, (int)(sizeof pattern_w / sizeof pattern_w[0]))) return false;

    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(pattern_w, &data);
    if (find == INVALID_HANDLE_VALUE) return true; /* empty or no access */

    do {
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;

        char name_utf8[1024];
        int bytes = WideCharToMultiByte(CP_UTF8, 0, data.cFileName, -1, name_utf8,
                                        (int)sizeof name_utf8, NULL, NULL);
        if (bytes <= 0) continue;

        int child_depth = depth + 1;
        char child_rel[1100];
        int cn = rel[0] ? snprintf(child_rel, sizeof child_rel, "%s/%s", rel, name_utf8)
                        : snprintf(child_rel, sizeof child_rel, "%s", name_utf8);
        if (cn <= 0 || (size_t)cn >= sizeof child_rel) continue;

        if (child_depth > MKT_CATEGORY_MAX_DEPTH) {
            MKT_LOG_WARN("Folder deeper than %d levels skipped: %s",
                         MKT_CATEGORY_MAX_DEPTH, child_rel);
            continue;
        }
        if (!list_push(out, child_rel)) {
            FindClose(find);
            return false;
        }
        if (!list_recursive(root, child_rel, child_depth, out)) {
            FindClose(find);
            return false;
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);
    return true;
}
#endif

#ifndef _WIN32
static bool list_recursive_posix(const char *root, const char *rel, int depth, mkt_relpath_list *out) {
    char dir_utf8[4096];
    if (rel && rel[0] != '\0') {
        if (!mkt_path_join(root, rel, dir_utf8, sizeof dir_utf8)) return false;
    } else {
        size_t len = strlen(root);
        if (len >= sizeof dir_utf8) return false;
        memcpy(dir_utf8, root, len + 1);
    }
    DIR *d = opendir(dir_utf8);
    if (!d) return true;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        char full[4096];
        int n = snprintf(full, sizeof full, "%s/%s", dir_utf8, ent->d_name);
        if (n <= 0 || (size_t)n >= sizeof full) continue;
        struct stat st;
        if (lstat(full, &st) != 0) continue;
        if (S_ISLNK(st.st_mode)) continue;
        if (!S_ISDIR(st.st_mode)) continue;

        char name_utf8[1024];
        snprintf(name_utf8, sizeof name_utf8, "%s", ent->d_name);
        if (!mkt_category_name_valid(name_utf8)) continue;

        int child_depth = depth + 1;
        char child_rel[2048];
        if (rel && rel[0] != '\0') {
            n = snprintf(child_rel, sizeof child_rel, "%s/%s", rel, name_utf8);
        } else {
            n = snprintf(child_rel, sizeof child_rel, "%s", name_utf8);
        }
        if (n <= 0 || (size_t)n >= sizeof child_rel) continue;
        if (child_depth > MKT_CATEGORY_MAX_DEPTH) continue;
        if (!list_push(out, child_rel)) {
            closedir(d);
            return false;
        }
        if (!list_recursive_posix(root, child_rel, child_depth, out)) {
            closedir(d);
            return false;
        }
    }
    closedir(d);
    return true;
}
#endif

mkt_error mkt_category_fs_list(const char *root, mkt_relpath_list *out) {
    if (!root || !out) return MKT_ERR_PATH;
    memset(out, 0, sizeof *out);
#ifdef _WIN32
    wchar_t root_w[1024];
    if (!to_wide_path(root, root_w, (int)(sizeof root_w / sizeof root_w[0]))) return MKT_ERR_PATH;
    DWORD attrs = GetFileAttributesW(root_w);
    if (attrs == INVALID_FILE_ATTRIBUTES) return MKT_ERR_NOT_FOUND;
    if (!(attrs & FILE_ATTRIBUTE_DIRECTORY)) return MKT_ERR_PATH;

    if (!list_recursive(root, "", 0, out)) {
        mkt_relpath_list_free(out);
        return MKT_ERR_IO;
    }
    if (out->count > 1) {
        qsort(out->items, out->count, sizeof *out->items, compare_paths);
    }
    return MKT_OK;
#else
    struct stat st;
    if (stat(root, &st) != 0) return MKT_ERR_NOT_FOUND;
    if (!S_ISDIR(st.st_mode)) return MKT_ERR_PATH;
    if (!list_recursive_posix(root, "", 0, out)) {
        mkt_relpath_list_free(out);
        return MKT_ERR_IO;
    }
    if (out->count > 1) {
        qsort(out->items, out->count, sizeof *out->items, compare_paths);
    }
    return MKT_OK;
#endif
}

static bool ci_equal(const char *a, const char *b) {
    while (*a && *b) {
        unsigned char ca = (unsigned char)*a;
        unsigned char cb = (unsigned char)*b;
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
        if (ca != cb) return false;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

bool mkt_book_filename_supported(const char *filename) {
    if (!filename) return false;
    const char *dot = strrchr(filename, '.');
    if (!dot || dot == filename) return false;
    const char *ext = dot + 1;
    return ci_equal(ext, "pdf") || ci_equal(ext, "doc") ||
           ci_equal(ext, "docx") || ci_equal(ext, "epub");
}

const char *mkt_book_format_from_name(const char *filename) {
    if (!filename) return NULL;
    const char *dot = strrchr(filename, '.');
    if (!dot || dot == filename) return NULL;
    const char *ext = dot + 1;
    if (ci_equal(ext, "pdf")) return "pdf";
    if (ci_equal(ext, "doc")) return "doc";
    if (ci_equal(ext, "docx")) return "docx";
    if (ci_equal(ext, "epub")) return "epub";
    return NULL;
}

mkt_error mkt_category_fs_count_root_books(const char *root, size_t *count_out) {
    if (!root || !count_out) return MKT_ERR_PATH;
    *count_out = 0;
#ifdef _WIN32
    wchar_t root_w[1024];
    if (!to_wide_path(root, root_w, (int)(sizeof root_w / sizeof root_w[0]))) return MKT_ERR_PATH;
    DWORD attrs = GetFileAttributesW(root_w);
    if (attrs == INVALID_FILE_ATTRIBUTES) return MKT_ERR_NOT_FOUND;
    if (!(attrs & FILE_ATTRIBUTE_DIRECTORY)) return MKT_ERR_PATH;

    wchar_t pattern_w[1200];
    int n = swprintf(pattern_w, sizeof pattern_w / sizeof pattern_w[0], L"%ls\\*", root_w);
    if (n <= 0) return MKT_ERR_PATH;

    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(pattern_w, &data);
    if (find == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        if (e == ERROR_FILE_NOT_FOUND) return MKT_OK; /* empty folder */
        if (e == ERROR_ACCESS_DENIED) return MKT_ERR_PERMISSION;
        return MKT_ERR_IO;
    }
    do {
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        char name_utf8[1024];
        int bytes = WideCharToMultiByte(CP_UTF8, 0, data.cFileName, -1, name_utf8,
                                        (int)sizeof name_utf8, NULL, NULL);
        if (bytes <= 0) continue;
        if (mkt_book_filename_supported(name_utf8)) (*count_out)++;
    } while (FindNextFileW(find, &data));
    FindClose(find);
    return MKT_OK;
#else
    (void)root;
    return MKT_ERR_UNSUPPORTED;
#endif
}

bool mkt_category_fs_exists(const char *root, const char *rel_path) {
#ifdef _WIN32
    if (mkt_category_relpath_valid(rel_path, NULL) != MKT_OK) return false;
    wchar_t path_w[1024];
    if (!full_wide_path(root, rel_path, path_w, (int)(sizeof path_w / sizeof path_w[0]))) return false;
    DWORD attrs = GetFileAttributesW(path_w);
    return attrs != INVALID_FILE_ATTRIBUTES && ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0);
#else
    (void)root;
    (void)rel_path;
    return false;
#endif
}

mkt_error mkt_category_fs_create(const char *root, const char *rel_path) {
    mkt_error err = mkt_category_relpath_valid(rel_path, NULL);
    if (err != MKT_OK) return err;
#ifdef _WIN32
    wchar_t path_w[1024];
    if (!full_wide_path(root, rel_path, path_w, (int)(sizeof path_w / sizeof path_w[0]))) {
        return MKT_ERR_PATH;
    }
    if (CreateDirectoryW(path_w, NULL)) return MKT_OK;
    DWORD e = GetLastError();
    if (e == ERROR_ALREADY_EXISTS) return MKT_ERR_EXISTS;
    if (e == ERROR_PATH_NOT_FOUND) return MKT_ERR_NOT_FOUND;
    if (e == ERROR_ACCESS_DENIED) return MKT_ERR_PERMISSION;
    return MKT_ERR_IO;
#else
    (void)root;
    return MKT_ERR_UNSUPPORTED;
#endif
}

mkt_error mkt_category_fs_rename(const char *root, const char *old_rel, const char *new_rel) {
    mkt_error err = mkt_category_relpath_valid(old_rel, NULL);
    if (err != MKT_OK) return err;
    err = mkt_category_relpath_valid(new_rel, NULL);
    if (err != MKT_OK) return err;
    if (strcmp(old_rel, new_rel) == 0) return MKT_ERR_EXISTS;
#ifdef _WIN32
    if (mkt_category_fs_exists(root, new_rel)) return MKT_ERR_EXISTS;
    wchar_t old_w[1024], new_w[1024];
    if (!full_wide_path(root, old_rel, old_w, (int)(sizeof old_w / sizeof old_w[0])) ||
        !full_wide_path(root, new_rel, new_w, (int)(sizeof new_w / sizeof new_w[0]))) {
        return MKT_ERR_PATH;
    }
    if (MoveFileW(old_w, new_w)) return MKT_OK;
    DWORD e = GetLastError();
    if (e == ERROR_ALREADY_EXISTS || e == ERROR_FILE_EXISTS) return MKT_ERR_EXISTS;
    if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) return MKT_ERR_NOT_FOUND;
    if (e == ERROR_ACCESS_DENIED || e == ERROR_SHARING_VIOLATION) return MKT_ERR_PERMISSION;
    return MKT_ERR_IO;
#else
    (void)root;
    return MKT_ERR_UNSUPPORTED;
#endif
}

mkt_error mkt_category_fs_delete_empty(const char *root, const char *rel_path) {
    mkt_error err = mkt_category_relpath_valid(rel_path, NULL);
    if (err != MKT_OK) return err;
#ifdef _WIN32
    wchar_t path_w[1024];
    if (!full_wide_path(root, rel_path, path_w, (int)(sizeof path_w / sizeof path_w[0]))) {
        return MKT_ERR_PATH;
    }
    DWORD attrs = GetFileAttributesW(path_w);
    if (attrs == INVALID_FILE_ATTRIBUTES) return MKT_ERR_NOT_FOUND;
    if (!(attrs & FILE_ATTRIBUTE_DIRECTORY)) return MKT_ERR_PATH;

    wchar_t pattern_w[1100];
    int n = swprintf(pattern_w, sizeof pattern_w / sizeof pattern_w[0], L"%ls\\*", path_w);
    if (n <= 0) return MKT_ERR_PATH;
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(pattern_w, &data);
    if (find != INVALID_HANDLE_VALUE) {
        bool non_empty = false;
        do {
            if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;
            non_empty = true;
            break;
        } while (FindNextFileW(find, &data));
        FindClose(find);
        if (non_empty) return MKT_ERR_NOT_EMPTY;
    } else {
        DWORD e = GetLastError();
        if (e == ERROR_ACCESS_DENIED) return MKT_ERR_PERMISSION;
    }

    if (RemoveDirectoryW(path_w)) return MKT_OK;
    DWORD e = GetLastError();
    if (e == ERROR_DIR_NOT_EMPTY) return MKT_ERR_NOT_EMPTY;
    if (e == ERROR_ACCESS_DENIED) return MKT_ERR_PERMISSION;
    if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) return MKT_ERR_NOT_FOUND;
    return MKT_ERR_IO;
#else
    (void)root;
    return MKT_ERR_UNSUPPORTED;
#endif
}
