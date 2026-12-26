#include "storage/repo_collections.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/data_dir.h"

void mkt_collection_list_free(mkt_collection_list *list) {
    if (!list) return;
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static bool collection_list_push(mkt_collection_list *list, const mkt_collection *coll) {
    if (list->count == list->cap) {
        size_t next = list->cap ? list->cap * 2 : 16;
        mkt_collection *items = realloc(list->items, next * sizeof *items);
        if (!items) return false;
        list->items = items;
        list->cap = next;
    }
    list->items[list->count++] = *coll;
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

static bool read_collection_row(sqlite3_stmt *stmt, mkt_collection *out) {
    if (!out) return false;
    memset(out, 0, sizeof *out);
    out->id = sqlite3_column_int64(stmt, 0);
    copy_col(stmt, 1, out->name, sizeof out->name);
    copy_col(stmt, 2, out->name_key, sizeof out->name_key);
    copy_col(stmt, 3, out->description, sizeof out->description);
    return true;
}

mkt_error mkt_repo_collections_list(mkt_db *db, mkt_collection_list *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT id, name, name_key, description FROM collections ORDER BY name COLLATE NOCASE;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    mkt_error err = MKT_OK;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        mkt_collection coll;
        read_collection_row(stmt, &coll);
        if (!collection_list_push(out, &coll)) {
            err = MKT_ERR_MEMORY;
            break;
        }
    }
    if (rc != SQLITE_DONE && err == MKT_OK) err = MKT_ERR_IO;
    sqlite3_finalize(stmt);
    if (err != MKT_OK) mkt_collection_list_free(out);
    return err;
}

mkt_error mkt_repo_collections_find(mkt_db *db, long long id, mkt_collection *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT id, name, name_key, description FROM collections WHERE id = ?1;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    mkt_error err = MKT_ERR_NOT_FOUND;
    if (rc == SQLITE_ROW) {
        read_collection_row(stmt, out);
        err = MKT_OK;
    } else if (rc != SQLITE_DONE) {
        err = MKT_ERR_IO;
    }
    sqlite3_finalize(stmt);
    return err;
}

mkt_error mkt_repo_collections_find_by_name(mkt_db *db, const char *name, mkt_collection *out) {
    if (!name || !name[0]) return MKT_ERR_IO;
    char key[512];
    if (!mkt_path_key(name, key, sizeof key)) return MKT_ERR_IO;
    if (out) memset(out, 0, sizeof *out);
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT id, name, name_key, description FROM collections WHERE name_key = ?1;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    mkt_error err = MKT_ERR_NOT_FOUND;
    if (rc == SQLITE_ROW) {
        if (out) read_collection_row(stmt, out);
        err = MKT_OK;
    } else if (rc != SQLITE_DONE) {
        err = MKT_ERR_IO;
    }
    sqlite3_finalize(stmt);
    return err;
}

mkt_error mkt_repo_collections_get_or_create(mkt_db *db, const char *name,
                                            const char *description, long long *id_out) {
    if (id_out) *id_out = 0;
    if (!name || !name[0]) return MKT_ERR_IO;
    char key[512];
    if (!mkt_path_key(name, key, sizeof key)) return MKT_ERR_IO;

    mkt_collection existing;
    memset(&existing, 0, sizeof existing);
    if (mkt_repo_collections_find_by_name(db, name, &existing) == MKT_OK) {
        if (id_out) *id_out = existing.id;
        return MKT_OK;
    }

    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "INSERT INTO collections(name, name_key, description) VALUES (?1, ?2, ?3);",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_text(stmt, 1, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, key, -1, SQLITE_TRANSIENT);
    if (description && description[0])
        sqlite3_bind_text(stmt, 3, description, -1, SQLITE_TRANSIENT);
    else
        sqlite3_bind_null(stmt, 3);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        if (mkt_repo_collections_find_by_name(db, name, &existing) == MKT_OK) {
            if (id_out) *id_out = existing.id;
            return MKT_OK;
        }
        return MKT_ERR_IO;
    }
    long long id = sqlite3_last_insert_rowid(db->handle);
    if (id <= 0) {
        if (mkt_repo_collections_find_by_name(db, name, &existing) == MKT_OK) {
            id = existing.id;
        } else {
            return MKT_ERR_IO;
        }
    }
    if (id_out) *id_out = id;
    return MKT_OK;
}

mkt_error mkt_repo_collections_rename(mkt_db *db, long long id, const char *new_name) {
    if (id <= 0 || !new_name || !new_name[0]) return MKT_ERR_IO;
    char key[512];
    if (!mkt_path_key(new_name, key, sizeof key)) return MKT_ERR_IO;

    mkt_collection other;
    memset(&other, 0, sizeof other);
    if (mkt_repo_collections_find_by_name(db, new_name, &other) == MKT_OK && other.id != id) {
        return MKT_ERR_IO;
    }

    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "UPDATE collections SET name = ?2, name_key = ?3 WHERE id = ?1;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    sqlite3_bind_text(stmt, 2, new_name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, key, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}

mkt_error mkt_repo_collections_delete(mkt_db *db, long long id) {
    if (id <= 0) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "DELETE FROM collections WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}

mkt_error mkt_repo_collections_assign(mkt_db *db, long long book_id, long long collection_id) {
    if (book_id <= 0 || collection_id <= 0) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "INSERT OR IGNORE INTO collection_books(collection_id, book_id) VALUES (?1, ?2);",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, collection_id);
    sqlite3_bind_int64(stmt, 2, book_id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}

mkt_error mkt_repo_collections_unassign(mkt_db *db, long long book_id, long long collection_id) {
    if (book_id <= 0 || collection_id <= 0) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "DELETE FROM collection_books WHERE collection_id = ?1 AND book_id = ?2;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, collection_id);
    sqlite3_bind_int64(stmt, 2, book_id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}

mkt_error mkt_repo_collections_clear_book(mkt_db *db, long long book_id) {
    if (book_id <= 0) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "DELETE FROM collection_books WHERE book_id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, book_id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}

mkt_error mkt_repo_collections_for_book(mkt_db *db, long long book_id,
                                       mkt_collection_list *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    if (book_id <= 0) return MKT_OK;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT c.id, c.name, c.name_key, c.description FROM collections c "
            "JOIN collection_books cb ON cb.collection_id = c.id "
            "WHERE cb.book_id = ?1 ORDER BY c.name COLLATE NOCASE;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, book_id);
    mkt_error err = MKT_OK;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        mkt_collection coll;
        read_collection_row(stmt, &coll);
        if (!collection_list_push(out, &coll)) {
            err = MKT_ERR_MEMORY;
            break;
        }
    }
    if (rc != SQLITE_DONE && err == MKT_OK) err = MKT_ERR_IO;
    sqlite3_finalize(stmt);
    if (err != MKT_OK) mkt_collection_list_free(out);
    return err;
}

mkt_error mkt_repo_collections_book_ids(mkt_db *db, long long collection_id,
                                       long long **ids_out, size_t *count_out) {
    if (ids_out) *ids_out = NULL;
    if (count_out) *count_out = 0;
    if (collection_id <= 0) return MKT_OK;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT COUNT(*) FROM collection_books WHERE collection_id = ?1;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, collection_id);
    long long n = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) n = sqlite3_column_int64(stmt, 0);
    sqlite3_finalize(stmt);
    if (n <= 0) return MKT_OK;

    long long *ids = malloc((size_t)n * sizeof *ids);
    if (!ids) return MKT_ERR_MEMORY;
    if (mkt_db_prepare(db,
            "SELECT book_id FROM collection_books WHERE collection_id = ?1 ORDER BY book_id;",
            &stmt) != MKT_OK) {
        free(ids);
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, collection_id);
    size_t i = 0;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW && i < (size_t)n) {
        ids[i++] = sqlite3_column_int64(stmt, 0);
    }
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        free(ids);
        return MKT_ERR_IO;
    }
    if (ids_out) *ids_out = ids;
    else free(ids);
    if (count_out) *count_out = (size_t)n;
    return MKT_OK;
}
