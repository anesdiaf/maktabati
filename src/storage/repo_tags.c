#include "storage/repo_tags.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/data_dir.h"

void mkt_tag_list_free(mkt_tag_list *list) {
    if (!list) return;
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static bool tag_list_push(mkt_tag_list *list, const mkt_tag *tag) {
    if (list->count == list->cap) {
        size_t next = list->cap ? list->cap * 2 : 16;
        mkt_tag *items = realloc(list->items, next * sizeof *items);
        if (!items) return false;
        list->items = items;
        list->cap = next;
    }
    list->items[list->count++] = *tag;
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

static bool read_tag_row(sqlite3_stmt *stmt, mkt_tag *out) {
    if (!out) return false;
    memset(out, 0, sizeof *out);
    out->id = sqlite3_column_int64(stmt, 0);
    copy_col(stmt, 1, out->name, sizeof out->name);
    copy_col(stmt, 2, out->name_key, sizeof out->name_key);
    return true;
}

mkt_error mkt_repo_tags_list(mkt_db *db, mkt_tag_list *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT id, name, name_key FROM tags ORDER BY name COLLATE NOCASE;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    mkt_error err = MKT_OK;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        mkt_tag tag;
        read_tag_row(stmt, &tag);
        if (!tag_list_push(out, &tag)) {
            err = MKT_ERR_MEMORY;
            break;
        }
    }
    if (rc != SQLITE_DONE && err == MKT_OK) err = MKT_ERR_IO;
    sqlite3_finalize(stmt);
    if (err != MKT_OK) mkt_tag_list_free(out);
    return err;
}

mkt_error mkt_repo_tags_find(mkt_db *db, long long id, mkt_tag *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT id, name, name_key FROM tags WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    mkt_error err = MKT_ERR_NOT_FOUND;
    if (rc == SQLITE_ROW) {
        read_tag_row(stmt, out);
        err = MKT_OK;
    } else if (rc != SQLITE_DONE) {
        err = MKT_ERR_IO;
    }
    sqlite3_finalize(stmt);
    return err;
}

mkt_error mkt_repo_tags_find_by_name(mkt_db *db, const char *name, mkt_tag *out) {
    if (!name || !name[0]) return MKT_ERR_IO;
    char key[512];
    if (!mkt_path_key(name, key, sizeof key)) return MKT_ERR_IO;
    if (out) memset(out, 0, sizeof *out);
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT id, name, name_key FROM tags WHERE name_key = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    mkt_error err = MKT_ERR_NOT_FOUND;
    if (rc == SQLITE_ROW) {
        if (out) read_tag_row(stmt, out);
        err = MKT_OK;
    } else if (rc != SQLITE_DONE) {
        err = MKT_ERR_IO;
    }
    sqlite3_finalize(stmt);
    return err;
}

mkt_error mkt_repo_tags_get_or_create(mkt_db *db, const char *name, long long *id_out) {
    if (id_out) *id_out = 0;
    if (!name || !name[0]) return MKT_ERR_IO;
    char key[512];
    if (!mkt_path_key(name, key, sizeof key)) return MKT_ERR_IO;

    mkt_tag existing;
    memset(&existing, 0, sizeof existing);
    if (mkt_repo_tags_find_by_name(db, name, &existing) == MKT_OK) {
        if (id_out) *id_out = existing.id;
        return MKT_OK;
    }

    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "INSERT INTO tags(name, name_key) VALUES (?1, ?2);", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_text(stmt, 1, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, key, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        /* Race or duplicate: try to fetch. */
        if (mkt_repo_tags_find_by_name(db, name, &existing) == MKT_OK) {
            if (id_out) *id_out = existing.id;
            return MKT_OK;
        }
        return MKT_ERR_IO;
    }
    long long id = sqlite3_last_insert_rowid(db->handle);
    if (id <= 0) {
        if (mkt_repo_tags_find_by_name(db, name, &existing) == MKT_OK) {
            id = existing.id;
        } else {
            return MKT_ERR_IO;
        }
    }
    if (id_out) *id_out = id;
    return MKT_OK;
}

mkt_error mkt_repo_tags_rename(mkt_db *db, long long id, const char *new_name) {
    if (id <= 0 || !new_name || !new_name[0]) return MKT_ERR_IO;
    char key[512];
    if (!mkt_path_key(new_name, key, sizeof key)) return MKT_ERR_IO;

    /* Reject if another tag already uses this name (case-insensitive). */
    mkt_tag other;
    memset(&other, 0, sizeof other);
    if (mkt_repo_tags_find_by_name(db, new_name, &other) == MKT_OK && other.id != id) {
        return MKT_ERR_IO;
    }

    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "UPDATE tags SET name = ?2, name_key = ?3 WHERE id = ?1;",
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

mkt_error mkt_repo_tags_delete(mkt_db *db, long long id) {
    if (id <= 0) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "DELETE FROM tags WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}

mkt_error mkt_repo_tags_assign(mkt_db *db, long long book_id, long long tag_id) {
    if (book_id <= 0 || tag_id <= 0) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "INSERT OR IGNORE INTO book_tags(book_id, tag_id) VALUES (?1, ?2);",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, book_id);
    sqlite3_bind_int64(stmt, 2, tag_id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}

mkt_error mkt_repo_tags_unassign(mkt_db *db, long long book_id, long long tag_id) {
    if (book_id <= 0 || tag_id <= 0) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "DELETE FROM book_tags WHERE book_id = ?1 AND tag_id = ?2;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, book_id);
    sqlite3_bind_int64(stmt, 2, tag_id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}

mkt_error mkt_repo_tags_clear_book(mkt_db *db, long long book_id) {
    if (book_id <= 0) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "DELETE FROM book_tags WHERE book_id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, book_id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}

mkt_error mkt_repo_tags_for_book(mkt_db *db, long long book_id, mkt_tag_list *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    if (book_id <= 0) return MKT_OK;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT t.id, t.name, t.name_key FROM tags t "
            "JOIN book_tags bt ON bt.tag_id = t.id "
            "WHERE bt.book_id = ?1 ORDER BY t.name COLLATE NOCASE;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, book_id);
    mkt_error err = MKT_OK;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        mkt_tag tag;
        read_tag_row(stmt, &tag);
        if (!tag_list_push(out, &tag)) {
            err = MKT_ERR_MEMORY;
            break;
        }
    }
    if (rc != SQLITE_DONE && err == MKT_OK) err = MKT_ERR_IO;
    sqlite3_finalize(stmt);
    if (err != MKT_OK) mkt_tag_list_free(out);
    return err;
}

mkt_error mkt_repo_tags_book_ids(mkt_db *db, long long tag_id, long long **ids_out,
                                  size_t *count_out) {
    if (ids_out) *ids_out = NULL;
    if (count_out) *count_out = 0;
    if (tag_id <= 0) return MKT_OK;
    /* Count first. */
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT COUNT(*) FROM book_tags WHERE tag_id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, tag_id);
    long long n = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) n = sqlite3_column_int64(stmt, 0);
    sqlite3_finalize(stmt);
    if (n <= 0) return MKT_OK;

    long long *ids = malloc((size_t)n * sizeof *ids);
    if (!ids) return MKT_ERR_MEMORY;
    if (mkt_db_prepare(db,
            "SELECT book_id FROM book_tags WHERE tag_id = ?1 ORDER BY book_id;",
            &stmt) != MKT_OK) {
        free(ids);
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, tag_id);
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
