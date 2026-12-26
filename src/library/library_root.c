#include "library/library_root.h"

#include "app/log.h"
#include "library/category_fs.h"
#include "platform/data_dir.h"
#include "platform/win_path.h"
#include "storage/repo_categories.h"
#include "storage/repo_settings.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <wchar.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

mkt_error mkt_library_validate_root(const char *root) {
    if (!root || root[0] == '\0') return MKT_ERR_PATH;
#ifdef _WIN32
    wchar_t wide[1024];
    if (!mkt_win32_utf8_to_wide(root, wide, (int)(sizeof wide / sizeof wide[0]))) {
        return MKT_ERR_PATH;
    }
    DWORD attrs = GetFileAttributesW(wide);
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        DWORD e = GetLastError();
        if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) return MKT_ERR_NOT_FOUND;
        return MKT_ERR_PERMISSION;
    }
    if (!(attrs & FILE_ATTRIBUTE_DIRECTORY)) return MKT_ERR_PATH;
    return MKT_OK;
#else
    struct stat st;
    if (stat(root, &st) != 0) {
        if (errno == ENOENT) return MKT_ERR_NOT_FOUND;
        return MKT_ERR_PERMISSION;
    }
    if (!S_ISDIR(st.st_mode)) return MKT_ERR_PATH;
    return MKT_OK;
#endif
}

bool mkt_library_get_root(mkt_db *db, char *out, size_t cap) {
    if (!db || !out || cap == 0) return false;
    bool found = false;
    if (mkt_settings_get(db, "library_root", out, cap, &found) != MKT_OK) return false;
    return found && out[0] != '\0';
}

mkt_error mkt_library_set_root(mkt_db *db, const char *root) {
    if (!db || !root) return MKT_ERR_PATH;
    mkt_error err = mkt_library_validate_root(root);
    if (err != MKT_OK) return err;
    err = mkt_settings_set(db, "library_root", root);
    if (err != MKT_OK) return err;
    return mkt_library_refresh_categories(db, root);
}

static int find_fs_path(const mkt_relpath_list *fs, const char *rel_path) {
    for (size_t i = 0; i < fs->count; i++) {
        if (strcmp(fs->items[i], rel_path) == 0) return (int)i;
    }
    return -1;
}

mkt_error mkt_library_refresh_categories(mkt_db *db, const char *root) {
    if (!db || !root) return MKT_ERR_PATH;
    mkt_error err = mkt_library_validate_root(root);
    if (err != MKT_OK) return err;

    mkt_relpath_list fs;
    err = mkt_category_fs_list(root, &fs);
    if (err != MKT_OK) return err;

    mkt_category_list db_list;
    err = mkt_repo_categories_list(db, &db_list);
    if (err != MKT_OK) {
        mkt_relpath_list_free(&fs);
        return err;
    }

    if (mkt_db_begin(db) != MKT_OK) {
        mkt_category_list_free(&db_list);
        mkt_relpath_list_free(&fs);
        return MKT_ERR_IO;
    }

    /* Remove categories whose folder no longer exists. Children first. */
    for (size_t i = db_list.count; i-- > 0;) {
        if (find_fs_path(&fs, db_list.items[i].rel_path) < 0) {
            if (mkt_repo_categories_delete_by_key(db, db_list.items[i].rel_path_key) != MKT_OK) {
                mkt_db_rollback(db);
                mkt_category_list_free(&db_list);
                mkt_relpath_list_free(&fs);
                return MKT_ERR_IO;
            }
        }
    }

    /* Upsert every existing folder, parents first (the list is sorted). */
    for (size_t i = 0; i < fs.count; i++) {
        const char *rel = fs.items[i];
        const char *slash = strrchr(rel, '/');
        const char *name = slash ? slash + 1 : rel;
        char parent[1024] = "";
        char parent_key[1024] = "";
        if (slash) {
            size_t plen = (size_t)(slash - rel);
            if (plen >= sizeof parent) {
                mkt_db_rollback(db);
                mkt_category_list_free(&db_list);
                mkt_relpath_list_free(&fs);
                return MKT_ERR_PATH;
            }
            memcpy(parent, rel, plen);
            parent[plen] = '\0';
            if (!mkt_path_key(parent, parent_key, sizeof parent_key)) {
                mkt_db_rollback(db);
                mkt_category_list_free(&db_list);
                mkt_relpath_list_free(&fs);
                return MKT_ERR_IO;
            }
        }
        char key[1024];
        if (!mkt_path_key(rel, key, sizeof key)) {
            mkt_db_rollback(db);
            mkt_category_list_free(&db_list);
            mkt_relpath_list_free(&fs);
            return MKT_ERR_IO;
        }
        if (mkt_repo_categories_upsert(db, slash ? parent_key : NULL, name, rel, key, NULL) != MKT_OK) {
            mkt_db_rollback(db);
            mkt_category_list_free(&db_list);
            mkt_relpath_list_free(&fs);
            return MKT_ERR_IO;
        }
    }

    if (mkt_db_commit(db) != MKT_OK) {
        mkt_db_rollback(db);
        mkt_category_list_free(&db_list);
        mkt_relpath_list_free(&fs);
        return MKT_ERR_IO;
    }
    mkt_category_list_free(&db_list);
    mkt_relpath_list_free(&fs);
    return MKT_OK;
}

mkt_error mkt_library_create_category(mkt_db *db, const char *root,
                                      const char *parent_rel, const char *name) {
    if (!db || !root || !name) return MKT_ERR_PATH;
    if (!mkt_category_name_valid(name)) return MKT_ERR_PATH;

    char rel[1024];
    int depth = 1;
    if (parent_rel && parent_rel[0] != '\0') {
        int pdepth = 0;
        mkt_error perr = mkt_category_relpath_valid(parent_rel, &pdepth);
        if (perr != MKT_OK) return perr;
        depth = pdepth + 1;
        int n = snprintf(rel, sizeof rel, "%s/%s", parent_rel, name);
        if (n <= 0 || (size_t)n >= sizeof rel) return MKT_ERR_PATH;
    } else {
        int n = snprintf(rel, sizeof rel, "%s", name);
        if (n <= 0 || (size_t)n >= sizeof rel) return MKT_ERR_PATH;
    }
    if (depth > MKT_CATEGORY_MAX_DEPTH) return MKT_ERR_DEPTH;

    mkt_error err = mkt_category_fs_create(root, rel);
    if (err != MKT_OK) return err;

    char key[1024], parent_key[1024] = "";
    if (!mkt_path_key(rel, key, sizeof key)) {
        mkt_category_fs_delete_empty(root, rel);
        return MKT_ERR_IO;
    }
    if (parent_rel && parent_rel[0] != '\0') {
        if (!mkt_path_key(parent_rel, parent_key, sizeof parent_key)) {
            mkt_category_fs_delete_empty(root, rel);
            return MKT_ERR_IO;
        }
    }
    err = mkt_repo_categories_upsert(db, parent_rel && parent_rel[0] ? parent_key : NULL,
                                     name, rel, key, NULL);
    if (err != MKT_OK) {
        /* Roll the folder back so the filesystem and database stay in step. */
        mkt_category_fs_delete_empty(root, rel);
        return err;
    }
    return MKT_OK;
}

mkt_error mkt_library_rename_category(mkt_db *db, const char *root,
                                      long long category_id, const char *new_name) {
    if (!db || !root || !new_name) return MKT_ERR_PATH;
    if (!mkt_category_name_valid(new_name)) return MKT_ERR_PATH;

    mkt_category cat;
    mkt_error err = mkt_repo_categories_find(db, category_id, &cat);
    if (err != MKT_OK) return err;

    const char *slash = strrchr(cat.rel_path, '/');
    char new_rel[1024];
    if (slash) {
        size_t plen = (size_t)(slash - cat.rel_path);
        if (plen + 1 + strlen(new_name) >= sizeof new_rel) return MKT_ERR_PATH;
        memcpy(new_rel, cat.rel_path, plen);
        new_rel[plen] = '/';
        strcpy(new_rel + plen + 1, new_name);
    } else {
        if (strlen(new_name) >= sizeof new_rel) return MKT_ERR_PATH;
        strcpy(new_rel, new_name);
    }
    err = mkt_category_relpath_valid(new_rel, NULL);
    if (err != MKT_OK) return err;
    if (strcmp(new_rel, cat.rel_path) == 0) return MKT_ERR_EXISTS;

    err = mkt_category_fs_rename(root, cat.rel_path, new_rel);
    if (err != MKT_OK) return err;

    char new_key[1024];
    if (!mkt_path_key(new_rel, new_key, sizeof new_key)) {
        mkt_category_fs_rename(root, new_rel, cat.rel_path);
        return MKT_ERR_IO;
    }
    err = mkt_repo_categories_rename_tree(db, cat.id, cat.rel_path, cat.rel_path_key,
                                          new_name, new_rel, new_key);
    if (err != MKT_OK) {
        /* Put the folder name back when the database update fails. */
        mkt_category_fs_rename(root, new_rel, cat.rel_path);
        return err;
    }
    return MKT_OK;
}

mkt_error mkt_library_delete_category(mkt_db *db, const char *root, long long category_id) {
    if (!db || !root) return MKT_ERR_PATH;
    mkt_category cat;
    mkt_error err = mkt_repo_categories_find(db, category_id, &cat);
    if (err != MKT_OK) return err;

    err = mkt_category_fs_delete_empty(root, cat.rel_path);
    if (err != MKT_OK) return err;

    err = mkt_repo_categories_delete_by_key(db, cat.rel_path_key);
    if (err != MKT_OK) {
        /* Try to restore the empty folder if the database delete failed. */
        mkt_category_fs_create(root, cat.rel_path);
        return err;
    }
    return MKT_OK;
}
