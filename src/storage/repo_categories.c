#include "storage/repo_categories.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void mkt_category_list_free(mkt_category_list *list) {
    if (!list) return;
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static bool list_push(mkt_category_list *list, const mkt_category *cat) {
    if (list->count == list->cap) {
        size_t next = list->cap ? list->cap * 2 : 16;
        mkt_category *items = realloc(list->items, next * sizeof *items);
        if (!items) return false;
        list->items = items;
        list->cap = next;
    }
    list->items[list->count++] = *cat;
    return true;
}

static void copy_col(sqlite3_stmt *stmt, int col, char *out, size_t cap) {
    const unsigned char *text = sqlite3_column_text(stmt, col);
    if (!text) {
        out[0] = '\0';
        return;
    }
    size_t len = strlen((const char *)text);
    if (len >= cap) len = cap - 1;
    memcpy(out, text, len);
    out[len] = '\0';
}

mkt_error mkt_repo_categories_list(mkt_db *db, mkt_category_list *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT id, COALESCE(parent_id, 0), name, rel_path, rel_path_key "
            "FROM categories ORDER BY rel_path;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    mkt_error err = MKT_OK;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        mkt_category cat;
        memset(&cat, 0, sizeof cat);
        cat.id = sqlite3_column_int64(stmt, 0);
        cat.parent_id = sqlite3_column_int64(stmt, 1);
        copy_col(stmt, 2, cat.name, sizeof cat.name);
        copy_col(stmt, 3, cat.rel_path, sizeof cat.rel_path);
        copy_col(stmt, 4, cat.rel_path_key, sizeof cat.rel_path_key);
        if (!list_push(out, &cat)) {
            err = MKT_ERR_MEMORY;
            break;
        }
    }
    if (rc != SQLITE_DONE && err == MKT_OK) err = MKT_ERR_IO;
    sqlite3_finalize(stmt);
    if (err != MKT_OK) mkt_category_list_free(out);
    return err;
}

mkt_error mkt_repo_categories_find(mkt_db *db, long long id, mkt_category *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT id, COALESCE(parent_id, 0), name, rel_path, rel_path_key "
            "FROM categories WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    mkt_error err = MKT_ERR_NOT_FOUND;
    if (rc == SQLITE_ROW) {
        out->id = sqlite3_column_int64(stmt, 0);
        out->parent_id = sqlite3_column_int64(stmt, 1);
        copy_col(stmt, 2, out->name, sizeof out->name);
        copy_col(stmt, 3, out->rel_path, sizeof out->rel_path);
        copy_col(stmt, 4, out->rel_path_key, sizeof out->rel_path_key);
        err = MKT_OK;
    } else if (rc != SQLITE_DONE) {
        err = MKT_ERR_IO;
    }
    sqlite3_finalize(stmt);
    return err;
}

mkt_error mkt_repo_categories_upsert(mkt_db *db, const char *parent_key,
                                     const char *name, const char *rel_path,
                                     const char *rel_path_key, long long *id_out) {
    if (!name || !rel_path || !rel_path_key) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "INSERT INTO categories(parent_id, name, rel_path, rel_path_key) "
            "VALUES ((SELECT id FROM categories WHERE rel_path_key = ?4), ?2, ?3, ?1) "
            "ON CONFLICT(rel_path_key) DO UPDATE SET "
            "  parent_id = excluded.parent_id, "
            "  name = excluded.name, "
            "  rel_path = excluded.rel_path, "
            "  updated_at = strftime('%Y-%m-%dT%H:%M:%fZ','now');", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_text(stmt, 1, rel_path_key, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, rel_path, -1, SQLITE_TRANSIENT);
    if (parent_key && parent_key[0] != '\0') {
        sqlite3_bind_text(stmt, 4, parent_key, -1, SQLITE_TRANSIENT);
    } else {
        sqlite3_bind_null(stmt, 4);
    }
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    if (id_out) {
        *id_out = sqlite3_last_insert_rowid(db->handle);
        /* On conflict update, last_insert_rowid is not the row id; query it. */
        sqlite3_stmt *sel = NULL;
        if (mkt_db_prepare(db, "SELECT id FROM categories WHERE rel_path_key = ?1;", &sel) == MKT_OK) {
            sqlite3_bind_text(sel, 1, rel_path_key, -1, SQLITE_TRANSIENT);
            if (sqlite3_step(sel) == SQLITE_ROW) *id_out = sqlite3_column_int64(sel, 0);
            sqlite3_finalize(sel);
        }
    }
    return MKT_OK;
}

mkt_error mkt_repo_categories_delete_by_key(mkt_db *db, const char *rel_path_key) {
    if (!rel_path_key) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "DELETE FROM categories WHERE rel_path_key = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_text(stmt, 1, rel_path_key, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}

mkt_error mkt_repo_categories_rename_tree(mkt_db *db, long long id,
                                          const char *old_rel, const char *old_key,
                                          const char *new_name, const char *new_rel,
                                          const char *new_key) {
    if (!old_rel || !old_key || !new_name || !new_rel || !new_key) return MKT_ERR_IO;

    size_t old_len = strlen(old_rel);
    size_t old_key_len = strlen(old_key);

    if (mkt_db_begin(db) != MKT_OK) return MKT_ERR_IO;

    bool ok = true;
    sqlite3_stmt *stmt = NULL;

    /* Descendant categories: replace the old prefix. */
    const char *sql_cats =
        "UPDATE categories SET "
        "  rel_path = ?1 || substr(rel_path, ?2 + 1), "
        "  rel_path_key = ?3 || substr(rel_path_key, ?4 + 1), "
        "  updated_at = strftime('%Y-%m-%dT%H:%M:%fZ','now') "
        "WHERE (substr(rel_path, 1, ?2) = ?5 AND substr(rel_path, ?2 + 1, 1) = '/') "
        "   OR (substr(rel_path_key, 1, ?4) = ?6 AND substr(rel_path_key, ?4 + 1, 1) = '/');";
    if (mkt_db_prepare(db, sql_cats, &stmt) == MKT_OK) {
        sqlite3_bind_text(stmt, 1, new_rel, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 2, (int)old_len);
        sqlite3_bind_text(stmt, 3, new_key, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 4, (int)old_key_len);
        sqlite3_bind_text(stmt, 5, old_rel, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 6, old_key, -1, SQLITE_TRANSIENT);
        ok = sqlite3_step(stmt) == SQLITE_DONE;
        sqlite3_finalize(stmt);
        stmt = NULL;
    } else {
        ok = false;
    }

    /* The renamed category itself. */
    if (ok) {
        if (mkt_db_prepare(db,
                "UPDATE categories SET rel_path = ?2, rel_path_key = ?3, name = ?4, "
                "  updated_at = strftime('%Y-%m-%dT%H:%M:%fZ','now') WHERE id = ?1;", &stmt) == MKT_OK) {
            sqlite3_bind_int64(stmt, 1, id);
            sqlite3_bind_text(stmt, 2, new_rel, -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 3, new_key, -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 4, new_name, -1, SQLITE_TRANSIENT);
            ok = sqlite3_step(stmt) == SQLITE_DONE;
            sqlite3_finalize(stmt);
            stmt = NULL;
        } else {
            ok = false;
        }
    }

    /* Book paths that live in the renamed folder or its subfolders. */
    if (ok) {
        const char *sql_books =
            "UPDATE books SET "
            "  rel_path = ?1 || substr(rel_path, ?2 + 1), "
            "  rel_path_key = ?3 || substr(rel_path_key, ?4 + 1), "
            "  updated_at = strftime('%Y-%m-%dT%H:%M:%fZ','now') "
            "WHERE (substr(rel_path, 1, ?2) = ?5 AND substr(rel_path, ?2 + 1, 1) = '/') "
            "   OR (substr(rel_path_key, 1, ?4) = ?6 AND substr(rel_path_key, ?4 + 1, 1) = '/');";
        if (mkt_db_prepare(db, sql_books, &stmt) == MKT_OK) {
            sqlite3_bind_text(stmt, 1, new_rel, -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(stmt, 2, (int)old_len);
            sqlite3_bind_text(stmt, 3, new_key, -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(stmt, 4, (int)old_key_len);
            sqlite3_bind_text(stmt, 5, old_rel, -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 6, old_key, -1, SQLITE_TRANSIENT);
            ok = sqlite3_step(stmt) == SQLITE_DONE;
            sqlite3_finalize(stmt);
            stmt = NULL;
        } else {
            ok = false;
        }
    }

    if (!ok) {
        mkt_db_rollback(db);
        return MKT_ERR_IO;
    }
    if (mkt_db_commit(db) != MKT_OK) {
        mkt_db_rollback(db);
        return MKT_ERR_IO;
    }
    return MKT_OK;
}
