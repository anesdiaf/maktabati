#include "storage/repo_notes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

void mkt_note_list_free(mkt_note_list *list) {
    if (!list) return;
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static bool note_list_push(mkt_note_list *list, const mkt_note *note) {
    if (list->count == list->cap) {
        size_t next = list->cap ? list->cap * 2 : 16;
        mkt_note *items = realloc(list->items, next * sizeof *items);
        if (!items) return false;
        list->items = items;
        list->cap = next;
    }
    list->items[list->count++] = *note;
    return true;
}

static bool read_note_row(sqlite3_stmt *stmt, mkt_note *out) {
    if (!out) return false;
    memset(out, 0, sizeof *out);
    out->id = sqlite3_column_int64(stmt, 0);
    out->book_id = sqlite3_column_int64(stmt, 1);
    copy_col(stmt, 2, out->title, sizeof out->title);
    copy_col(stmt, 3, out->body, sizeof out->body);
    if (sqlite3_column_type(stmt, 4) != SQLITE_NULL) out->page = sqlite3_column_int(stmt, 4);
    if (sqlite3_column_type(stmt, 5) != SQLITE_NULL) copy_col(stmt, 5, out->chapter, sizeof out->chapter);
    if (sqlite3_column_type(stmt, 6) != SQLITE_NULL) copy_col(stmt, 6, out->position_label, sizeof out->position_label);
    if (sqlite3_column_type(stmt, 7) != SQLITE_NULL) copy_col(stmt, 7, out->created_at, sizeof out->created_at);
    if (sqlite3_column_type(stmt, 8) != SQLITE_NULL) copy_col(stmt, 8, out->updated_at, sizeof out->updated_at);
    return true;
}

mkt_error mkt_repo_notes_list(mkt_db *db, long long book_id, mkt_note_list *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    if (book_id <= 0) return MKT_OK;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT id, book_id, title, body, page, chapter, position_label, created_at, updated_at "
            "FROM notes WHERE book_id = ?1 ORDER BY updated_at DESC, id DESC;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, book_id);
    mkt_error err = MKT_OK;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        mkt_note note;
        read_note_row(stmt, &note);
        if (!note_list_push(out, &note)) {
            err = MKT_ERR_MEMORY;
            break;
        }
    }
    if (rc != SQLITE_DONE && err == MKT_OK) err = MKT_ERR_IO;
    sqlite3_finalize(stmt);
    if (err != MKT_OK) mkt_note_list_free(out);
    return err;
}

mkt_error mkt_repo_notes_create(mkt_db *db, long long book_id, const char *title,
                                const char *body, int page, const char *chapter,
                                const char *position_label, long long *id_out) {
    if (id_out) *id_out = 0;
    if (book_id <= 0) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "INSERT INTO notes(book_id, title, body, page, chapter, position_label) "
            "VALUES (?1, ?2, ?3, ?4, ?5, ?6);",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, book_id);
    if (title && title[0]) sqlite3_bind_text(stmt, 2, title, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 2);
    if (body && body[0]) sqlite3_bind_text(stmt, 3, body, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 3);
    if (page > 0) sqlite3_bind_int(stmt, 4, page);
    else sqlite3_bind_null(stmt, 4);
    if (chapter && chapter[0]) sqlite3_bind_text(stmt, 5, chapter, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 5);
    if (position_label && position_label[0]) sqlite3_bind_text(stmt, 6, position_label, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 6);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    if (id_out) *id_out = sqlite3_last_insert_rowid(db->handle);
    return MKT_OK;
}

mkt_error mkt_repo_notes_update(mkt_db *db, long long id, const char *title,
                                const char *body, int page, const char *chapter,
                                const char *position_label) {
    if (id <= 0) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "UPDATE notes SET title = ?2, body = ?3, page = ?4, chapter = ?5, "
            "position_label = ?6, updated_at = strftime('%Y-%m-%dT%H:%M:%fZ','now') WHERE id = ?1;",
            &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    if (title && title[0]) sqlite3_bind_text(stmt, 2, title, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 2);
    if (body && body[0]) sqlite3_bind_text(stmt, 3, body, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 3);
    if (page > 0) sqlite3_bind_int(stmt, 4, page);
    else sqlite3_bind_null(stmt, 4);
    if (chapter && chapter[0]) sqlite3_bind_text(stmt, 5, chapter, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 5);
    if (position_label && position_label[0]) sqlite3_bind_text(stmt, 6, position_label, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, 6);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}

mkt_error mkt_repo_notes_delete(mkt_db *db, long long id) {
    if (id <= 0) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "DELETE FROM notes WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return MKT_ERR_IO;
    return MKT_OK;
}
