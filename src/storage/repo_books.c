#include "storage/repo_books.h"

#include "platform/data_dir.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void mkt_book_scan_rows_free(mkt_book_scan_rows *rows) {
    if (!rows) return;
    free(rows->items);
    rows->items = NULL;
    rows->count = 0;
    rows->cap = 0;
}

static bool rows_push(mkt_book_scan_rows *rows, const mkt_book_scan_row *row) {
    if (rows->count == rows->cap) {
        size_t next = rows->cap ? rows->cap * 2 : 128;
        mkt_book_scan_row *items = realloc(rows->items, next * sizeof *items);
        if (!items) return false;
        rows->items = items;
        rows->cap = next;
    }
    rows->items[rows->count++] = *row;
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

mkt_error mkt_repo_books_load_scan_rows(mkt_db *db, mkt_book_scan_rows *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT id, COALESCE(category_id, 0), COALESCE(file_size, -1), "
            "       COALESCE(mtime_ns, -1), missing_at IS NOT NULL, "
            "       COALESCE(hidden, 0) != 0, "
            "       metadata_checked_at IS NOT NULL, rel_path_key, "
            "       cover_path IS NOT NULL AND cover_path <> '', "
            "       COALESCE(cover_kind, ''), COALESCE(content_hash, '')"
            "FROM books;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    mkt_error err = MKT_OK;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        mkt_book_scan_row row;
        memset(&row, 0, sizeof row);
        row.id = sqlite3_column_int64(stmt, 0);
        row.category_id = sqlite3_column_int64(stmt, 1);
        row.file_size = sqlite3_column_int64(stmt, 2);
        row.mtime_ns = sqlite3_column_int64(stmt, 3);
        row.missing = sqlite3_column_int(stmt, 4) != 0;
        row.hidden = sqlite3_column_int(stmt, 5) != 0;
        row.metadata_checked = sqlite3_column_int(stmt, 6) != 0;
        copy_col(stmt, 7, row.rel_path_key, sizeof row.rel_path_key);
        row.has_cover = sqlite3_column_int(stmt, 8) != 0;
        copy_col(stmt, 9, row.cover_kind, sizeof row.cover_kind);
        copy_col(stmt, 10, row.content_hash, sizeof row.content_hash);
        if (!rows_push(out, &row)) {
            err = MKT_ERR_MEMORY;
            break;
        }
    }
    if (rc != SQLITE_DONE && err == MKT_OK) err = MKT_ERR_IO;
    sqlite3_finalize(stmt);
    if (err != MKT_OK) mkt_book_scan_rows_free(out);
    return err;
}

mkt_error mkt_repo_books_insert_scan(mkt_db *db, const mkt_book_new *book, long long *id_out) {
    if (!book || !book->filename || !book->rel_path || !book->rel_path_key || !book->format) {
        return MKT_ERR_IO;
    }
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "INSERT INTO books(category_id, filename, rel_path, rel_path_key, format, "
            "                  file_size, mtime_ns) "
            "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7);", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    if (book->category_id > 0) sqlite3_bind_int64(stmt, 1, book->category_id);
    else sqlite3_bind_null(stmt, 1);
    sqlite3_bind_text(stmt, 2, book->filename, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, book->rel_path, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, book->rel_path_key, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, book->format, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 6, book->file_size);
    sqlite3_bind_int64(stmt, 7, book->mtime_ns);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    if (id_out) *id_out = (long long)sqlite3_last_insert_rowid(db->handle);
    return MKT_OK;
}

mkt_error mkt_repo_books_update_scan(mkt_db *db, long long id, long long category_id,
                                     long long file_size, long long mtime_ns) {
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "UPDATE books SET category_id = ?2, file_size = ?3, mtime_ns = ?4, "
            "  missing_at = NULL, metadata_checked_at = NULL, updated_at = strftime('%Y-%m-%dT%H:%M:%fZ','now') "
            "WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    if (category_id > 0) sqlite3_bind_int64(stmt, 2, category_id);
    else sqlite3_bind_null(stmt, 2);
    sqlite3_bind_int64(stmt, 3, file_size);
    sqlite3_bind_int64(stmt, 4, mtime_ns);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MKT_OK : MKT_ERR_IO;
}

mkt_error mkt_repo_books_mark_missing(mkt_db *db, long long id) {
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "UPDATE books SET missing_at = strftime('%Y-%m-%dT%H:%M:%fZ','now'), "
            "  updated_at = strftime('%Y-%m-%dT%H:%M:%fZ','now') "
            "WHERE id = ?1 AND missing_at IS NULL;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MKT_OK : MKT_ERR_IO;
}

mkt_error mkt_repo_scan_error_add(mkt_db *db, const char *rel_path, const char *message) {
    if (!message) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "INSERT INTO scan_errors(rel_path, message) VALUES (?1, ?2);", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    if (rel_path && rel_path[0]) sqlite3_bind_text(stmt, 1, rel_path, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 1);
    sqlite3_bind_text(stmt, 2, message, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MKT_OK : MKT_ERR_IO;
}

mkt_error mkt_repo_scan_errors_clear(mkt_db *db) {
    return mkt_db_exec(db, "DELETE FROM scan_errors;");
}

void mkt_scan_error_list_free(mkt_scan_error_list *list) {
    if (!list) return;
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

mkt_error mkt_repo_scan_errors_list(mkt_db *db, mkt_scan_error_list *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "SELECT rel_path, message FROM scan_errors ORDER BY id;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        if (out->count == out->cap) {
            size_t next = out->cap ? out->cap * 2 : 16;
            mkt_scan_error_item *items = realloc(out->items, next * sizeof *items);
            if (!items) {
                sqlite3_finalize(stmt);
                mkt_scan_error_list_free(out);
                return MKT_ERR_MEMORY;
            }
            out->items = items;
            out->cap = next;
        }
        mkt_scan_error_item *it = &out->items[out->count++];
        memset(it, 0, sizeof *it);
        const unsigned char *rp = sqlite3_column_text(stmt, 0);
        const unsigned char *msg = sqlite3_column_text(stmt, 1);
        if (rp) snprintf(it->rel_path, sizeof it->rel_path, "%s", (const char *)rp);
        if (msg) snprintf(it->message, sizeof it->message, "%s", (const char *)msg);
    }
    sqlite3_finalize(stmt);
    return MKT_OK;
}

void mkt_book_list_free(mkt_book_list *list) {
    if (!list) return;
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static bool book_list_push(mkt_book_list *list, const mkt_book_list_item *item) {
    if (list->count == list->cap) {
        size_t next = list->cap ? list->cap * 2 : 128;
        mkt_book_list_item *items = realloc(list->items, next * sizeof *items);
        if (!items) return false;
        list->items = items;
        list->cap = next;
    }
    list->items[list->count++] = *item;
    return true;
}

mkt_error mkt_repo_books_list_all(mkt_db *db, mkt_book_list *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT b.id, COALESCE(b.category_id, 0), b.filename, b.rel_path, b.format, "
            "       b.missing_at IS NOT NULL, COALESCE(b.title, ''), "
            "       COALESCE(b.cover_path, ''), COALESCE(b.cover_kind, ''), "
            "       COALESCE((SELECT a.name FROM book_authors ba "
            "                 JOIN authors a ON a.id = ba.author_id "
            "                 WHERE ba.book_id = b.id "
            "                 ORDER BY ba.position, a.name LIMIT 1), ''), "
            "       COALESCE(b.pub_year, 0), COALESCE(p.name, ''), "
            "       COALESCE(b.added_at, ''), COALESCE(b.content_hash, '') "
            "FROM books b LEFT JOIN publishers p ON p.id = b.publisher_id "
            "WHERE COALESCE(b.hidden, 0) = 0 "
            "ORDER BY b.filename COLLATE NOCASE, b.id;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    mkt_error err = MKT_OK;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        mkt_book_list_item item;
        memset(&item, 0, sizeof item);
        item.id = sqlite3_column_int64(stmt, 0);
        item.category_id = sqlite3_column_int64(stmt, 1);
        copy_col(stmt, 2, item.filename, sizeof item.filename);
        copy_col(stmt, 3, item.rel_path, sizeof item.rel_path);
        copy_col(stmt, 4, item.format, sizeof item.format);
        item.missing = sqlite3_column_int(stmt, 5) != 0;
        copy_col(stmt, 6, item.title, sizeof item.title);
        copy_col(stmt, 7, item.cover_path, sizeof item.cover_path);
        copy_col(stmt, 8, item.cover_kind, sizeof item.cover_kind);
        copy_col(stmt, 9, item.author, sizeof item.author);
        item.pub_year = sqlite3_column_int(stmt, 10);
        copy_col(stmt, 11, item.publisher, sizeof item.publisher);
        copy_col(stmt, 12, item.added_at, sizeof item.added_at);
        copy_col(stmt, 13, item.content_hash, sizeof item.content_hash);
        if (!book_list_push(out, &item)) {
            err = MKT_ERR_MEMORY;
            break;
        }
    }
    if (rc != SQLITE_DONE && err == MKT_OK) err = MKT_ERR_IO;
    sqlite3_finalize(stmt);
    if (err != MKT_OK) mkt_book_list_free(out);
    return err;
}

mkt_error mkt_repo_books_move_path(mkt_db *db, long long id, long long category_id,
                                   const char *filename, const char *rel_path,
                                   const char *rel_path_key) {
    if (!filename || !rel_path || !rel_path_key) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "UPDATE books SET category_id = ?2, filename = ?3, rel_path = ?4, "
            "  rel_path_key = ?5, missing_at = NULL, "
            "  updated_at = strftime('%Y-%m-%dT%H:%M:%fZ','now') "
            "WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    if (category_id > 0) sqlite3_bind_int64(stmt, 2, category_id);
    else sqlite3_bind_null(stmt, 2);
    sqlite3_bind_text(stmt, 3, filename, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, rel_path, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, rel_path_key, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MKT_OK : MKT_ERR_IO;
}

mkt_error mkt_repo_books_hide(mkt_db *db, long long id) {
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "UPDATE books SET hidden = 1, "
            "  updated_at = strftime('%Y-%m-%dT%H:%M:%fZ','now') "
            "WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MKT_OK : MKT_ERR_IO;
}

mkt_error mkt_repo_books_delete(mkt_db *db, long long id) {
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "DELETE FROM books WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MKT_OK : MKT_ERR_IO;
}

mkt_error mkt_repo_books_delete_other_by_key(mkt_db *db, const char *rel_path_key,
                                             long long keep_id) {
    if (!rel_path_key) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "DELETE FROM books WHERE rel_path_key = ?1 AND id != ?2;",
                       &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_text(stmt, 1, rel_path_key, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 2, keep_id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MKT_OK : MKT_ERR_IO;
}

static mkt_error upsert_named_entity(mkt_db *db, const char *insert_sql,
                                     const char *select_sql, const char *name,
                                     long long *id_out) {
    if (id_out) *id_out = 0;
    if (!name || !name[0]) return MKT_OK;
    char key[512];
    if (!mkt_path_key(name, key, sizeof key)) return MKT_ERR_IO;

    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, insert_sql, &stmt) != MKT_OK) return MKT_ERR_IO;
    sqlite3_bind_text(stmt, 1, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, key, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;

    long long id = 0;
    if (mkt_db_prepare(db, select_sql, &stmt) != MKT_OK) return MKT_ERR_IO;
    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
    if (sqlite3_step(stmt) == SQLITE_ROW) id = sqlite3_column_int64(stmt, 0);
    sqlite3_finalize(stmt);
    if (id <= 0) return MKT_ERR_IO;
    if (id_out) *id_out = id;
    return MKT_OK;
}

mkt_error mkt_repo_books_mark_metadata_checked(mkt_db *db, long long id) {
    if (!db || id <= 0) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "UPDATE books SET metadata_checked_at = strftime('%Y-%m-%dT%H:%M:%fZ','now') "
            "WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MKT_OK : MKT_ERR_IO;
}

static void bind_text_or_null(sqlite3_stmt *stmt, int idx, const char *text) {
    if (text && text[0]) sqlite3_bind_text(stmt, idx, text, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, idx);
}

/* Trim leading and trailing ASCII whitespace. Returns false when the result
 * does not fit in dst. */
static bool trim_copy(const char *src, char *dst, size_t cap) {
    if (!dst || cap == 0) return false;
    dst[0] = '\0';
    if (!src) return true;
    const char *start = src;
    while (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n') start++;
    const char *end = start + strlen(start);
    while (end > start &&
           (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) {
        end--;
    }
    size_t len = (size_t)(end - start);
    if (len >= cap) return false;
    memcpy(dst, start, len);
    dst[len] = '\0';
    return true;
}

/* Turn a comma-separated author list into "Name, Name" with trimmed, non-empty
 * names. Returns false when the normalized list does not fit in out. */
static bool normalize_authors(const char *authors, char *out, size_t cap) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    if (!authors) return true;
    size_t used = 0;
    const char *p = authors;
    while (*p) {
        const char *comma = strchr(p, ',');
        const char *end = comma ? comma : p + strlen(p);
        const char *start = p;
        while (start < end && (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n')) {
            start++;
        }
        const char *stop = end;
        while (stop > start &&
               (stop[-1] == ' ' || stop[-1] == '\t' || stop[-1] == '\r' || stop[-1] == '\n')) {
            stop--;
        }
        size_t len = (size_t)(stop - start);
        if (len > 0) {
            size_t sep = used > 0 ? 2u : 0u;
            if (len + sep + 1u > cap - used) return false;
            if (sep) {
                out[used++] = ',';
                out[used++] = ' ';
            }
            memcpy(out + used, start, len);
            used += len;
            out[used] = '\0';
        }
        if (!comma) break;
        p = comma + 1;
    }
    return true;
}

static unsigned load_user_fields(mkt_db *db, long long id) {
    unsigned fields = 0;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "SELECT COALESCE(user_fields, 0) FROM books WHERE id = ?1;",
                       &stmt) != MKT_OK) {
        return 0;
    }
    sqlite3_bind_int64(stmt, 1, id);
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        fields = (unsigned)sqlite3_column_int64(stmt, 0);
    }
    sqlite3_finalize(stmt);
    return fields;
}

static mkt_error replace_user_authors(mkt_db *db, long long id, const char *normalized) {
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "DELETE FROM book_authors WHERE book_id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;

    int position = 0;
    const char *p = normalized;
    while (p && *p) {
        const char *comma = strchr(p, ',');
        const char *end = comma ? comma : p + strlen(p);
        const char *start = p;
        while (start < end && (*start == ' ' || *start == '\t')) start++;
        const char *stop = end;
        while (stop > start && (stop[-1] == ' ' || stop[-1] == '\t')) stop--;
        size_t len = (size_t)(stop - start);
        if (len >= 700) return MKT_ERR_IO;
        if (len > 0) {
            char name[700];
            memcpy(name, start, len);
            name[len] = '\0';
            long long author_id = 0;
            if (upsert_named_entity(db,
                    "INSERT OR IGNORE INTO authors(name, name_key) VALUES (?1, ?2);",
                    "SELECT id FROM authors WHERE name_key = ?1;",
                    name, &author_id) != MKT_OK) {
                return MKT_ERR_IO;
            }
            if (mkt_db_prepare(db,
                    "INSERT OR IGNORE INTO book_authors(book_id, author_id, position) "
                    "VALUES (?1, ?2, ?3);", &stmt) != MKT_OK) {
                return MKT_ERR_IO;
            }
            sqlite3_bind_int64(stmt, 1, id);
            sqlite3_bind_int64(stmt, 2, author_id);
            sqlite3_bind_int(stmt, 3, position);
            rc = sqlite3_step(stmt);
            sqlite3_finalize(stmt);
            if (rc != SQLITE_DONE) return MKT_ERR_IO;
            position++;
        }
        if (!comma) break;
        p = comma + 1;
    }
    return MKT_OK;
}

static bool join_detail_authors(const mkt_book_details *d, char *out, size_t cap) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    size_t used = 0;
    for (size_t i = 0; i < d->author_count; i++) {
        const char *name = d->authors[i];
        if (!name || !name[0]) continue;
        const char *sep = used > 0 ? ", " : "";
        int n = snprintf(out + used, cap - used, "%s%s", sep, name);
        if (n < 0 || (size_t)n >= cap - used) return false;
        used += (size_t)n;
    }
    return true;
}

mkt_error mkt_repo_books_set_metadata(mkt_db *db, long long id,
                                      const mkt_book_metadata_values *v) {
    if (!db || !v || id <= 0) return MKT_ERR_IO;

    /* Fields edited in the app keep their values when the document is read
     * again. All other fields follow the document metadata. */
    unsigned user_fields = load_user_fields(db, id);

    long long publisher_id = 0;
    if (v->publisher && v->publisher[0] &&
        (user_fields & MKT_BOOK_FIELD_PUBLISHER) == 0) {
        if (upsert_named_entity(db,
                "INSERT OR IGNORE INTO publishers(name, name_key) VALUES (?1, ?2);",
                "SELECT id FROM publishers WHERE name_key = ?1;",
                v->publisher, &publisher_id) != MKT_OK) {
            return MKT_ERR_IO;
        }
    }

    /* Replace document authors with the extracted list unless the user
     * edited them in the app. */
    sqlite3_stmt *stmt = NULL;
    if ((user_fields & MKT_BOOK_FIELD_AUTHORS) == 0) {
        if (mkt_db_prepare(db, "DELETE FROM book_authors WHERE book_id = ?1;", &stmt) != MKT_OK) {
            return MKT_ERR_IO;
        }
        sqlite3_bind_int64(stmt, 1, id);
        int rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        if (rc != SQLITE_DONE) return MKT_ERR_IO;

        for (size_t i = 0; i < v->author_count; i++) {
            const char *name = v->authors[i];
            if (!name || !name[0]) continue;
            long long author_id = 0;
            if (upsert_named_entity(db,
                    "INSERT OR IGNORE INTO authors(name, name_key) VALUES (?1, ?2);",
                    "SELECT id FROM authors WHERE name_key = ?1;",
                    name, &author_id) != MKT_OK) {
                return MKT_ERR_IO;
            }
            if (mkt_db_prepare(db,
                    "INSERT OR IGNORE INTO book_authors(book_id, author_id, position) "
                    "VALUES (?1, ?2, ?3);", &stmt) != MKT_OK) {
                return MKT_ERR_IO;
            }
            sqlite3_bind_int64(stmt, 1, id);
            sqlite3_bind_int64(stmt, 2, author_id);
            sqlite3_bind_int(stmt, 3, (int)i);
            rc = sqlite3_step(stmt);
            sqlite3_finalize(stmt);
            if (rc != SQLITE_DONE) return MKT_ERR_IO;
        }
    }

    const char *title = (v->title && v->title[0]) ? v->title : NULL;
    char title_key[1024];
    const char *key = NULL;
    if (title) {
        if (mkt_path_key(title, title_key, sizeof title_key)) key = title_key;
    }

    /* Bit checks mirror mkt_book_field: 1 title, 2 authors, 4 publisher,
     * 8 year, 16 country, 32 language, 64 identifiers, 128 description. */
    if (mkt_db_prepare(db,
            "UPDATE books SET "
            "  title = CASE WHEN title_source = 'user' OR (user_fields & 1) != 0 "
            "               THEN title ELSE ?2 END, "
            "  title_key = CASE WHEN title_source = 'user' OR (user_fields & 1) != 0 "
            "                   THEN title_key ELSE ?3 END, "
            "  title_source = CASE WHEN title_source = 'user' OR (user_fields & 1) != 0 "
            "                      THEN title_source "
            "                      WHEN ?2 IS NULL THEN NULL ELSE 'document' END, "
            "  publisher_id = CASE WHEN (user_fields & 4) != 0 THEN publisher_id ELSE ?4 END, "
            "  pub_year = CASE WHEN (user_fields & 8) != 0 THEN pub_year ELSE ?5 END, "
            "  language = CASE WHEN (user_fields & 32) != 0 THEN language ELSE ?6 END, "
            "  identifiers = CASE WHEN (user_fields & 64) != 0 THEN identifiers ELSE ?7 END, "
            "  description = CASE WHEN (user_fields & 128) != 0 THEN description ELSE ?8 END, "
            "  raw_metadata = ?9, "
            "  page_count = ?10, "
            "  metadata_checked_at = strftime('%Y-%m-%dT%H:%M:%fZ','now'), "
            "  updated_at = strftime('%Y-%m-%dT%H:%M:%fZ','now') "
            "WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    if (title) sqlite3_bind_text(stmt, 2, title, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 2);
    if (key) sqlite3_bind_text(stmt, 3, key, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 3);
    if (publisher_id > 0) sqlite3_bind_int64(stmt, 4, publisher_id);
    else sqlite3_bind_null(stmt, 4);
    if (v->pub_year > 0) sqlite3_bind_int(stmt, 5, v->pub_year);
    else sqlite3_bind_null(stmt, 5);
    if (v->language && v->language[0]) sqlite3_bind_text(stmt, 6, v->language, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 6);
    if (v->identifiers && v->identifiers[0]) sqlite3_bind_text(stmt, 7, v->identifiers, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 7);
    if (v->description && v->description[0]) sqlite3_bind_text(stmt, 8, v->description, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 8);
    if (v->raw_metadata && v->raw_metadata[0]) sqlite3_bind_text(stmt, 9, v->raw_metadata, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 9);
    if (v->page_count > 0) sqlite3_bind_int(stmt, 10, v->page_count);
    else sqlite3_bind_null(stmt, 10);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MKT_OK : MKT_ERR_IO;
}

mkt_error mkt_repo_books_update_app_metadata(mkt_db *db, long long id,
                                             const mkt_book_metadata_edit *edit) {
    if (!db || !db->handle || id <= 0 || !edit) return MKT_ERR_IO;
    if (edit->pub_year < 0 || edit->pub_year > 9999) return MKT_ERR_IO;

    char title[256], authors[700], publisher[256], country[128], language[64],
        identifiers[512], description[2048];
    if (!trim_copy(edit->title, title, sizeof title)) return MKT_ERR_IO;
    if (!normalize_authors(edit->authors, authors, sizeof authors)) return MKT_ERR_IO;
    if (!trim_copy(edit->publisher, publisher, sizeof publisher)) return MKT_ERR_IO;
    if (!trim_copy(edit->country, country, sizeof country)) return MKT_ERR_IO;
    if (!trim_copy(edit->language, language, sizeof language)) return MKT_ERR_IO;
    if (!trim_copy(edit->identifiers, identifiers, sizeof identifiers)) return MKT_ERR_IO;
    if (!trim_copy(edit->description, description, sizeof description)) return MKT_ERR_IO;

    if (mkt_db_begin(db) != MKT_OK) return MKT_ERR_IO;

    mkt_book_details cur;
    mkt_error err = mkt_repo_books_get_details(db, id, &cur);
    if (err != MKT_OK) {
        mkt_db_rollback(db);
        return err;
    }

    char cur_authors[700];
    if (!join_detail_authors(&cur, cur_authors, sizeof cur_authors)) cur_authors[0] = '\0';

    unsigned fields = cur.user_fields;
    if (strcmp(cur.title_source, "user") == 0) fields |= MKT_BOOK_FIELD_TITLE;

    bool title_changed = strcmp(cur.title, title) != 0;
    bool authors_changed = strcmp(cur_authors, authors) != 0;
    bool publisher_changed = strcmp(cur.publisher, publisher) != 0;
    bool year_changed = cur.pub_year != edit->pub_year;
    bool country_changed = strcmp(cur.country, country) != 0;
    bool language_changed = strcmp(cur.language, language) != 0;
    bool identifiers_changed = strcmp(cur.identifiers, identifiers) != 0;
    bool description_changed = strcmp(cur.description, description) != 0;

    if (title_changed) fields |= MKT_BOOK_FIELD_TITLE;
    if (authors_changed) fields |= MKT_BOOK_FIELD_AUTHORS;
    if (publisher_changed) fields |= MKT_BOOK_FIELD_PUBLISHER;
    if (year_changed) fields |= MKT_BOOK_FIELD_YEAR;
    if (country_changed) fields |= MKT_BOOK_FIELD_COUNTRY;
    if (language_changed) fields |= MKT_BOOK_FIELD_LANGUAGE;
    if (identifiers_changed) fields |= MKT_BOOK_FIELD_IDENTIFIERS;
    if (description_changed) fields |= MKT_BOOK_FIELD_DESCRIPTION;

    long long publisher_id = 0;
    if (publisher[0]) {
        if (upsert_named_entity(db,
                "INSERT OR IGNORE INTO publishers(name, name_key) VALUES (?1, ?2);",
                "SELECT id FROM publishers WHERE name_key = ?1;",
                publisher, &publisher_id) != MKT_OK) {
            mkt_book_details_free(&cur);
            mkt_db_rollback(db);
            return MKT_ERR_IO;
        }
    }

    if (authors_changed) {
        err = replace_user_authors(db, id, authors);
        if (err != MKT_OK) {
            mkt_book_details_free(&cur);
            mkt_db_rollback(db);
            return err;
        }
    }

    char title_key[1024];
    const char *key = NULL;
    if (title[0]) {
        if (!mkt_path_key(title, title_key, sizeof title_key)) {
            mkt_book_details_free(&cur);
            mkt_db_rollback(db);
            return MKT_ERR_IO;
        }
        key = title_key;
    }
    const char *title_source = (fields & MKT_BOOK_FIELD_TITLE) ? "user" : cur.title_source;

    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "UPDATE books SET title = ?2, title_key = ?3, title_source = ?4, "
            "  publisher_id = ?5, pub_year = ?6, country = ?7, language = ?8, "
            "  identifiers = ?9, description = ?10, user_fields = ?11, "
            "  updated_at = strftime('%Y-%m-%dT%H:%M:%fZ','now') "
            "WHERE id = ?1;", &stmt) != MKT_OK) {
        mkt_book_details_free(&cur);
        mkt_db_rollback(db);
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    bind_text_or_null(stmt, 2, title);
    bind_text_or_null(stmt, 3, key);
    bind_text_or_null(stmt, 4, title_source);
    if (publisher_id > 0) sqlite3_bind_int64(stmt, 5, publisher_id);
    else sqlite3_bind_null(stmt, 5);
    if (edit->pub_year > 0) sqlite3_bind_int(stmt, 6, edit->pub_year);
    else sqlite3_bind_null(stmt, 6);
    bind_text_or_null(stmt, 7, country);
    bind_text_or_null(stmt, 8, language);
    bind_text_or_null(stmt, 9, identifiers);
    bind_text_or_null(stmt, 10, description);
    sqlite3_bind_int64(stmt, 11, (sqlite3_int64)fields);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    mkt_book_details_free(&cur);
    if (rc != SQLITE_DONE) {
        mkt_db_rollback(db);
        return MKT_ERR_IO;
    }
    if (mkt_db_commit(db) != MKT_OK) {
        mkt_db_rollback(db);
        return MKT_ERR_IO;
    }
    return MKT_OK;
}

mkt_error mkt_repo_books_set_cover(mkt_db *db, long long id, const char *cover_path,
                                   const char *cover_kind) {
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "UPDATE books SET cover_path = ?2, cover_kind = ?3, "
            "  updated_at = strftime('%Y-%m-%dT%H:%M:%fZ','now') "
            "WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    if (cover_path && cover_path[0]) sqlite3_bind_text(stmt, 2, cover_path, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 2);
    if (cover_kind && cover_kind[0]) sqlite3_bind_text(stmt, 3, cover_kind, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 3);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MKT_OK : MKT_ERR_IO;
}

mkt_error mkt_repo_books_set_content_hash(mkt_db *db, long long id, const char *hash) {
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "UPDATE books SET content_hash = ?2, "
            "  updated_at = strftime('%Y-%m-%dT%H:%M:%fZ','now') "
            "WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    if (hash && hash[0]) sqlite3_bind_text(stmt, 2, hash, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 2);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MKT_OK : MKT_ERR_IO;
}

mkt_error mkt_repo_books_list_duplicates(mkt_db *db, mkt_book_list *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT b.id, COALESCE(b.category_id, 0), b.filename, b.rel_path, b.format, "
            "       b.missing_at IS NOT NULL, COALESCE(b.title, ''), "
            "       COALESCE(b.cover_path, ''), COALESCE(b.cover_kind, ''), "
            "       COALESCE((SELECT a.name FROM book_authors ba "
            "                 JOIN authors a ON a.id = ba.author_id "
            "                 WHERE ba.book_id = b.id "
            "                 ORDER BY ba.position, a.name LIMIT 1), ''), "
            "       COALESCE(b.pub_year, 0), COALESCE(p.name, ''), "
            "       COALESCE(b.added_at, ''), COALESCE(b.content_hash, '') "
            "FROM books b LEFT JOIN publishers p ON p.id = b.publisher_id "
            "WHERE COALESCE(b.hidden, 0) = 0 AND b.content_hash IS NOT NULL "
            "  AND b.content_hash IN (SELECT content_hash FROM books "
            "                          WHERE content_hash IS NOT NULL "
            "                          GROUP BY content_hash HAVING COUNT(*) > 1) "
            "ORDER BY b.content_hash, b.filename COLLATE NOCASE;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    mkt_error err = MKT_OK;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        mkt_book_list_item item;
        memset(&item, 0, sizeof item);
        item.id = sqlite3_column_int64(stmt, 0);
        item.category_id = sqlite3_column_int64(stmt, 1);
        copy_col(stmt, 2, item.filename, sizeof item.filename);
        copy_col(stmt, 3, item.rel_path, sizeof item.rel_path);
        copy_col(stmt, 4, item.format, sizeof item.format);
        item.missing = sqlite3_column_int(stmt, 5) != 0;
        copy_col(stmt, 6, item.title, sizeof item.title);
        copy_col(stmt, 7, item.cover_path, sizeof item.cover_path);
        copy_col(stmt, 8, item.cover_kind, sizeof item.cover_kind);
        copy_col(stmt, 9, item.author, sizeof item.author);
        item.pub_year = sqlite3_column_int(stmt, 10);
        copy_col(stmt, 11, item.publisher, sizeof item.publisher);
        copy_col(stmt, 12, item.added_at, sizeof item.added_at);
        copy_col(stmt, 13, item.content_hash, sizeof item.content_hash);
        if (!book_list_push(out, &item)) { err = MKT_ERR_MEMORY; break; }
    }
    if (rc != SQLITE_DONE && err == MKT_OK) err = MKT_ERR_IO;
    sqlite3_finalize(stmt);
    if (err != MKT_OK) mkt_book_list_free(out);
    return err;
}

mkt_error mkt_repo_books_get_cover(mkt_db *db, long long id, char *cover_path,
                                   size_t cover_path_cap, char *cover_kind,
                                   size_t cover_kind_cap) {
    if (cover_path && cover_path_cap) cover_path[0] = '\0';
    if (cover_kind && cover_kind_cap) cover_kind[0] = '\0';
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT COALESCE(cover_path, ''), COALESCE(cover_kind, '') "
            "FROM books WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    mkt_error err = MKT_ERR_NOT_FOUND;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        if (cover_path && cover_path_cap) copy_col(stmt, 0, cover_path, cover_path_cap);
        if (cover_kind && cover_kind_cap) copy_col(stmt, 1, cover_kind, cover_kind_cap);
        err = MKT_OK;
    }
    sqlite3_finalize(stmt);
    return err;
}

mkt_error mkt_repo_books_get_cover_text(mkt_db *db, long long id, char *title,
                                        size_t title_cap, char *author,
                                        size_t author_cap) {
    if (title && title_cap) title[0] = '\0';
    if (author && author_cap) author[0] = '\0';
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT COALESCE(title, ''), "
            "       COALESCE((SELECT a.name FROM book_authors ba "
            "                 JOIN authors a ON a.id = ba.author_id "
            "                 WHERE ba.book_id = books.id "
            "                 ORDER BY ba.position, a.name LIMIT 1), '') "
            "FROM books WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    mkt_error err = MKT_ERR_NOT_FOUND;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        if (title && title_cap) copy_col(stmt, 0, title, title_cap);
        if (author && author_cap) copy_col(stmt, 1, author, author_cap);
        err = MKT_OK;
    }
    sqlite3_finalize(stmt);
    return err;
}

void mkt_book_details_free(mkt_book_details *details) {
    if (!details) return;
    if (details->authors) {
        for (size_t i = 0; i < details->author_count; i++) free(details->authors[i]);
        free(details->authors);
    }
    memset(details, 0, sizeof *details);
}

static bool details_push_author(mkt_book_details *details, const char *name) {
    size_t len = name ? strlen(name) : 0;
    char *copy = malloc(len + 1);
    if (!copy) return false;
    if (len) memcpy(copy, name, len);
    copy[len] = '\0';
    char **grown = realloc(details->authors, (details->author_count + 1) * sizeof *grown);
    if (!grown) {
        free(copy);
        return false;
    }
    details->authors = grown;
    details->authors[details->author_count++] = copy;
    return true;
}

mkt_error mkt_repo_books_get_details(mkt_db *db, long long id, mkt_book_details *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    if (!db || id <= 0) return MKT_ERR_NOT_FOUND;

    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT b.id, COALESCE(b.category_id, 0), b.filename, b.rel_path, b.format, "
            "       COALESCE(b.file_size, 0), b.missing_at IS NOT NULL, "
            "       COALESCE(b.title, ''), COALESCE(b.title_source, ''), "
            "       COALESCE(p.name, ''), COALESCE(b.pub_year, 0), "
            "       COALESCE(b.country, ''), COALESCE(b.language, ''), "
            "       COALESCE(b.identifiers, ''), COALESCE(b.description, ''), "
            "       COALESCE(b.cover_path, ''), COALESCE(b.cover_kind, ''), "
            "       COALESCE(b.added_at, ''), COALESCE(b.user_fields, 0), "
            "       COALESCE(b.page_count, 0) "
            "FROM books b LEFT JOIN publishers p ON p.id = b.publisher_id "
            "WHERE b.id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    mkt_error err = MKT_ERR_NOT_FOUND;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        out->id = sqlite3_column_int64(stmt, 0);
        out->category_id = sqlite3_column_int64(stmt, 1);
        copy_col(stmt, 2, out->filename, sizeof out->filename);
        copy_col(stmt, 3, out->rel_path, sizeof out->rel_path);
        copy_col(stmt, 4, out->format, sizeof out->format);
        out->file_size = sqlite3_column_int64(stmt, 5);
        out->missing = sqlite3_column_int(stmt, 6) != 0;
        copy_col(stmt, 7, out->title, sizeof out->title);
        copy_col(stmt, 8, out->title_source, sizeof out->title_source);
        copy_col(stmt, 9, out->publisher, sizeof out->publisher);
        out->pub_year = sqlite3_column_int(stmt, 10);
        copy_col(stmt, 11, out->country, sizeof out->country);
        copy_col(stmt, 12, out->language, sizeof out->language);
        copy_col(stmt, 13, out->identifiers, sizeof out->identifiers);
        copy_col(stmt, 14, out->description, sizeof out->description);
        copy_col(stmt, 15, out->cover_path, sizeof out->cover_path);
        copy_col(stmt, 16, out->cover_kind, sizeof out->cover_kind);
        copy_col(stmt, 17, out->added_at, sizeof out->added_at);
        out->user_fields = (unsigned)sqlite3_column_int64(stmt, 18);
        out->page_count = sqlite3_column_int(stmt, 19);
        err = MKT_OK;
    }
    sqlite3_finalize(stmt);
    if (err != MKT_OK) return err;

    if (mkt_db_prepare(db,
            "SELECT a.name FROM book_authors ba "
            "JOIN authors a ON a.id = ba.author_id "
            "WHERE ba.book_id = ?1 ORDER BY ba.position, a.name;", &stmt) != MKT_OK) {
        mkt_book_details_free(out);
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        const unsigned char *name = sqlite3_column_text(stmt, 0);
        if (name && !details_push_author(out, (const char *)name)) {
            sqlite3_finalize(stmt);
            mkt_book_details_free(out);
            return MKT_ERR_MEMORY;
        }
    }
    if (rc != SQLITE_DONE) {
        sqlite3_finalize(stmt);
        mkt_book_details_free(out);
        return MKT_ERR_IO;
    }
    sqlite3_finalize(stmt);
    return MKT_OK;
}

mkt_error mkt_repo_books_relink(mkt_db *db, long long id, const char *rel_path) {
    if (!db || !db->handle || id <= 0 || !rel_path || !rel_path[0]) return MKT_ERR_IO;
    char key[1024];
    if (!mkt_path_key(rel_path, key, sizeof key)) return MKT_ERR_IO;
    const char *base = rel_path;
    for (const char *p = rel_path; *p; p++) {
        if (*p == '/' || *p == '\\') base = p + 1;
    }
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "UPDATE books SET rel_path = ?2, rel_path_key = ?3, filename = ?4, "
            "missing_at = NULL, updated_at = strftime('%Y-%m-%dT%H:%M:%fZ','now') "
            "WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    sqlite3_bind_text(stmt, 2, rel_path, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, key, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, base, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MKT_OK : MKT_ERR_IO;
}
