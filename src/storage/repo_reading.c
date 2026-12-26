#include "storage/repo_reading.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/data_dir.h"

void mkt_reading_list_list_free(mkt_reading_list_list *list) {
    if (!list) return;
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static bool reading_list_list_push(mkt_reading_list_list *list, const mkt_reading_list *rl) {
    if (list->count == list->cap) {
        size_t next = list->cap ? list->cap * 2 : 16;
        mkt_reading_list *items = realloc(list->items, next * sizeof *items);
        if (!items) return false;
        list->items = items;
        list->cap = next;
    }
    list->items[list->count++] = *rl;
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

static bool read_reading_list_row(sqlite3_stmt *stmt, mkt_reading_list *out) {
    if (!out) return false;
    memset(out, 0, sizeof *out);
    out->id = sqlite3_column_int64(stmt, 0);
    copy_col(stmt, 1, out->name, sizeof out->name);
    copy_col(stmt, 2, out->name_key, sizeof out->name_key);
    copy_col(stmt, 3, out->description, sizeof out->description);
    return true;
}

mkt_error mkt_repo_reading_lists_list(mkt_db *db, mkt_reading_list_list *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT id, name, name_key, description FROM reading_lists ORDER BY name COLLATE NOCASE;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    mkt_error err = MKT_OK;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        mkt_reading_list rl;
        read_reading_list_row(stmt, &rl);
        if (!reading_list_list_push(out, &rl)) {
            err = MKT_ERR_MEMORY;
            break;
        }
    }
    if (rc != SQLITE_DONE && err == MKT_OK) err = MKT_ERR_IO;
    sqlite3_finalize(stmt);
    if (err != MKT_OK) mkt_reading_list_list_free(out);
    return err;
}

mkt_error mkt_repo_reading_lists_find(mkt_db *db, long long id, mkt_reading_list *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT id, name, name_key, description FROM reading_lists WHERE id = ?1;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    mkt_error err = MKT_ERR_NOT_FOUND;
    if (rc == SQLITE_ROW) {
        read_reading_list_row(stmt, out);
        err = MKT_OK;
    } else if (rc != SQLITE_DONE) {
        err = MKT_ERR_IO;
    }
    sqlite3_finalize(stmt);
    return err;
}

mkt_error mkt_repo_reading_lists_find_by_name(mkt_db *db, const char *name, mkt_reading_list *out) {
    if (!name || !name[0]) return MKT_ERR_IO;
    char key[512];
    if (!mkt_path_key(name, key, sizeof key)) return MKT_ERR_IO;
    if (out) memset(out, 0, sizeof *out);
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT id, name, name_key, description FROM reading_lists WHERE name_key = ?1;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    mkt_error err = MKT_ERR_NOT_FOUND;
    if (rc == SQLITE_ROW) {
        if (out) read_reading_list_row(stmt, out);
        err = MKT_OK;
    } else if (rc != SQLITE_DONE) {
        err = MKT_ERR_IO;
    }
    sqlite3_finalize(stmt);
    return err;
}

mkt_error mkt_repo_reading_lists_get_or_create(mkt_db *db, const char *name,
                                              const char *description, long long *id_out) {
    if (id_out) *id_out = 0;
    if (!name || !name[0]) return MKT_ERR_IO;
    char key[512];
    if (!mkt_path_key(name, key, sizeof key)) return MKT_ERR_IO;

    mkt_reading_list existing;
    memset(&existing, 0, sizeof existing);
    if (mkt_repo_reading_lists_find_by_name(db, name, &existing) == MKT_OK) {
        if (id_out) *id_out = existing.id;
        return MKT_OK;
    }

    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "INSERT INTO reading_lists(name, name_key, description) VALUES (?1, ?2, ?3);",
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
        if (mkt_repo_reading_lists_find_by_name(db, name, &existing) == MKT_OK) {
            if (id_out) *id_out = existing.id;
            return MKT_OK;
        }
        return MKT_ERR_IO;
    }
    long long id = sqlite3_last_insert_rowid(db->handle);
    if (id <= 0) {
        if (mkt_repo_reading_lists_find_by_name(db, name, &existing) == MKT_OK) {
            id = existing.id;
        } else {
            return MKT_ERR_IO;
        }
    }
    if (id_out) *id_out = id;
    return MKT_OK;
}

mkt_error mkt_repo_reading_lists_rename(mkt_db *db, long long id, const char *new_name) {
    if (id <= 0 || !new_name || !new_name[0]) return MKT_ERR_IO;
    char key[512];
    if (!mkt_path_key(new_name, key, sizeof key)) return MKT_ERR_IO;

    mkt_reading_list other;
    memset(&other, 0, sizeof other);
    if (mkt_repo_reading_lists_find_by_name(db, new_name, &other) == MKT_OK && other.id != id) {
        return MKT_ERR_IO;
    }

    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "UPDATE reading_lists SET name = ?2, name_key = ?3 WHERE id = ?1;",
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

mkt_error mkt_repo_reading_lists_delete(mkt_db *db, long long id) {
    if (id <= 0) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "DELETE FROM reading_lists WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}

mkt_error mkt_repo_reading_lists_assign(mkt_db *db, long long book_id, long long list_id,
                                       int position, int priority) {
    if (book_id <= 0 || list_id <= 0) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "INSERT OR IGNORE INTO reading_list_books(list_id, book_id, position, priority) VALUES (?1, ?2, ?3, ?4);",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, list_id);
    sqlite3_bind_int64(stmt, 2, book_id);
    sqlite3_bind_int(stmt, 3, position);
    sqlite3_bind_int(stmt, 4, priority);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}

mkt_error mkt_repo_reading_lists_unassign(mkt_db *db, long long book_id, long long list_id) {
    if (book_id <= 0 || list_id <= 0) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "DELETE FROM reading_list_books WHERE list_id = ?1 AND book_id = ?2;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, list_id);
    sqlite3_bind_int64(stmt, 2, book_id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}

mkt_error mkt_repo_reading_lists_for_book(mkt_db *db, long long book_id,
                                         mkt_reading_list_list *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    if (book_id <= 0) return MKT_OK;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT rl.id, rl.name, rl.name_key, rl.description FROM reading_lists rl "
            "JOIN reading_list_books rlb ON rlb.list_id = rl.id "
            "WHERE rlb.book_id = ?1 ORDER BY rl.name COLLATE NOCASE;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, book_id);
    mkt_error err = MKT_OK;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        mkt_reading_list rl;
        read_reading_list_row(stmt, &rl);
        if (!reading_list_list_push(out, &rl)) {
            err = MKT_ERR_MEMORY;
            break;
        }
    }
    if (rc != SQLITE_DONE && err == MKT_OK) err = MKT_ERR_IO;
    sqlite3_finalize(stmt);
    if (err != MKT_OK) mkt_reading_list_list_free(out);
    return err;
}

mkt_error mkt_repo_reading_lists_book_ids(mkt_db *db, long long list_id,
                                         long long **ids_out, size_t *count_out) {
    if (ids_out) *ids_out = NULL;
    if (count_out) *count_out = 0;
    if (list_id <= 0) return MKT_OK;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT COUNT(*) FROM reading_list_books WHERE list_id = ?1;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, list_id);
    long long n = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) n = sqlite3_column_int64(stmt, 0);
    sqlite3_finalize(stmt);
    if (n <= 0) return MKT_OK;

    long long *ids = malloc((size_t)n * sizeof *ids);
    if (!ids) return MKT_ERR_MEMORY;
    if (mkt_db_prepare(db,
            "SELECT book_id FROM reading_list_books WHERE list_id = ?1 ORDER BY book_id;",
            &stmt) != MKT_OK) {
        free(ids);
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, list_id);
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

mkt_error mkt_repo_reading_status_set(mkt_db *db, long long book_id, int status) {
    if (book_id <= 0) return MKT_ERR_IO;
    const char *key = NULL;
    if (status != MKT_READING_STATUS_UNSET && status != MKT_READING_STATUS_ANY) {
        key = mkt_reading_status_key(status);
        if (!key) return MKT_ERR_IO;
    }
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "INSERT INTO reading_progress(book_id, status) VALUES (?1, ?2) "
            "ON CONFLICT(book_id) DO UPDATE SET status = excluded.status;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, book_id);
    if (key) sqlite3_bind_text(stmt, 2, key, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 2);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}

mkt_error mkt_repo_reading_status_get(mkt_db *db, long long book_id, int *status_out) {
    if (status_out) *status_out = MKT_READING_STATUS_UNSET;
    if (book_id <= 0) return MKT_OK;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT status FROM reading_progress WHERE book_id = ?1;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, book_id);
    int rc = sqlite3_step(stmt);
    int result = MKT_READING_STATUS_UNSET;
    if (rc == SQLITE_ROW) {
        const unsigned char *text = sqlite3_column_text(stmt, 0);
        if (text) {
            for (int s = MKT_READING_STATUS_MUST_READ; s < MKT_READING_STATUS_COUNT; s++) {
                const char *key = mkt_reading_status_key(s);
                if (key && strcmp((const char *)text, key) == 0) {
                    result = s;
                    break;
                }
            }
        }
    } else if (rc != SQLITE_DONE) {
        sqlite3_finalize(stmt);
        return MKT_ERR_IO;
    }
    sqlite3_finalize(stmt);
    if (status_out) *status_out = result;
    return MKT_OK;
}

mkt_error mkt_repo_reading_progress_get(mkt_db *db, long long book_id,
                                        mkt_reading_progress *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    out->status = MKT_READING_STATUS_UNSET;
    if (book_id <= 0) return MKT_OK;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT status, position_kind, page, total_pages, chapter, percent, "
            "started_at, last_read_at, completed_at FROM reading_progress WHERE book_id = ?1;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, book_id);
    int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        out->has_row = true;
        const unsigned char *status_text = sqlite3_column_text(stmt, 0);
        if (status_text) {
            for (int s = MKT_READING_STATUS_MUST_READ; s < MKT_READING_STATUS_COUNT; s++) {
                const char *key = mkt_reading_status_key(s);
                if (key && strcmp((const char *)status_text, key) == 0) {
                    out->status = s;
                    break;
                }
            }
        }
        const unsigned char *kind_text = sqlite3_column_text(stmt, 1);
        if (kind_text) copy_col(stmt, 1, out->position_kind, sizeof out->position_kind);
        if (sqlite3_column_type(stmt, 2) != SQLITE_NULL) out->page = sqlite3_column_int(stmt, 2);
        if (sqlite3_column_type(stmt, 3) != SQLITE_NULL) out->total_pages = sqlite3_column_int(stmt, 3);
        if (sqlite3_column_type(stmt, 4) != SQLITE_NULL) copy_col(stmt, 4, out->chapter, sizeof out->chapter);
        if (sqlite3_column_type(stmt, 5) != SQLITE_NULL) out->percent = sqlite3_column_double(stmt, 5);
        if (sqlite3_column_type(stmt, 6) != SQLITE_NULL) copy_col(stmt, 6, out->started_at, sizeof out->started_at);
        if (sqlite3_column_type(stmt, 7) != SQLITE_NULL) copy_col(stmt, 7, out->last_read_at, sizeof out->last_read_at);
        if (sqlite3_column_type(stmt, 8) != SQLITE_NULL) copy_col(stmt, 8, out->completed_at, sizeof out->completed_at);
    } else if (rc != SQLITE_DONE) {
        sqlite3_finalize(stmt);
        return MKT_ERR_IO;
    }
    sqlite3_finalize(stmt);
    return MKT_OK;
}

mkt_error mkt_repo_reading_progress_update(mkt_db *db, long long book_id,
                                           const mkt_reading_progress *in) {
    if (book_id <= 0 || !in) return MKT_ERR_IO;
    const char *status_key = NULL;
    if (in->status != MKT_READING_STATUS_UNSET && in->status != MKT_READING_STATUS_ANY) {
        status_key = mkt_reading_status_key(in->status);
    }
    const char *kind = in->position_kind[0] ? in->position_kind : NULL;
    const char *chapter = in->chapter[0] ? in->chapter : NULL;

    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "INSERT INTO reading_progress(book_id, status, position_kind, page, total_pages, chapter, percent, "
            "started_at, last_read_at, completed_at) VALUES ("
            "?1, ?2, ?3, ?4, ?5, ?6, ?7, "
            "COALESCE((SELECT started_at FROM reading_progress WHERE book_id=?1), strftime('%Y-%m-%dT%H:%M:%fZ','now')), "
            "strftime('%Y-%m-%dT%H:%M:%fZ','now'), "
            "CASE WHEN ?2='completed' OR ?7 >= 100 THEN COALESCE((SELECT completed_at FROM reading_progress WHERE book_id=?1), strftime('%Y-%m-%dT%H:%M:%fZ','now')) ELSE (SELECT completed_at FROM reading_progress WHERE book_id=?1) END) "
            "ON CONFLICT(book_id) DO UPDATE SET "
            "status = COALESCE(excluded.status, reading_progress.status), "
            "position_kind = excluded.position_kind, "
            "page = excluded.page, "
            "total_pages = excluded.total_pages, "
            "chapter = excluded.chapter, "
            "percent = excluded.percent, "
            "started_at = COALESCE(reading_progress.started_at, excluded.started_at), "
            "last_read_at = excluded.last_read_at, "
            "completed_at = CASE WHEN excluded.status='completed' OR excluded.percent>=100 THEN COALESCE(reading_progress.completed_at, excluded.completed_at) ELSE reading_progress.completed_at END;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, book_id);
    if (status_key) sqlite3_bind_text(stmt, 2, status_key, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 2);
    if (kind) sqlite3_bind_text(stmt, 3, kind, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 3);
    if (in->page > 0) sqlite3_bind_int(stmt, 4, in->page);
    else sqlite3_bind_null(stmt, 4);
    if (in->total_pages > 0) sqlite3_bind_int(stmt, 5, in->total_pages);
    else sqlite3_bind_null(stmt, 5);
    if (chapter) sqlite3_bind_text(stmt, 6, chapter, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 6);
    sqlite3_bind_double(stmt, 7, in->percent);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}

mkt_error mkt_repo_reading_progress_mark_complete(mkt_db *db, long long book_id) {
    if (book_id <= 0) return MKT_ERR_IO;
    mkt_reading_progress current;
    memset(&current, 0, sizeof current);
    (void)mkt_repo_reading_progress_get(db, book_id, &current);
    current.status = MKT_READING_STATUS_COMPLETED;
    current.percent = 100.0;
    if (current.position_kind[0] == '\0') {
        snprintf(current.position_kind, sizeof current.position_kind, "percent");
    }
    return mkt_repo_reading_progress_update(db, book_id, &current);
}
