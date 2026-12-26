#include "storage/repo_search.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* SQL text builder (fixed SQL fragments only; values are always bound)      */
/* ------------------------------------------------------------------------ */

typedef struct search_sql {
    char *data;
    size_t len;
    size_t cap;
    bool oom;
} search_sql;

static void sql_free(search_sql *sql) {
    free(sql->data);
    sql->data = NULL;
    sql->len = 0;
    sql->cap = 0;
    sql->oom = false;
}

static void sql_reserve(search_sql *sql, size_t add) {
    if (sql->oom) return;
    if (sql->len + add + 1 <= sql->cap) return;
    size_t next = sql->cap ? sql->cap : 1024;
    while (next < sql->len + add + 1) next *= 2;
    char *grown = realloc(sql->data, next);
    if (!grown) {
        sql->oom = true;
        return;
    }
    sql->data = grown;
    sql->cap = next;
}

static void sql_append(search_sql *sql, const char *text) {
    size_t add = strlen(text);
    sql_reserve(sql, add);
    if (sql->oom) return;
    memcpy(sql->data + sql->len, text, add);
    sql->len += add;
    sql->data[sql->len] = '\0';
}

static void sql_appendf(search_sql *sql, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    va_list copy;
    va_copy(copy, ap);
    int add = vsnprintf(NULL, 0, fmt, copy);
    va_end(copy);
    if (add < 0) {
        sql->oom = true;
        va_end(ap);
        return;
    }
    sql_reserve(sql, (size_t)add);
    if (!sql->oom) {
        vsnprintf(sql->data + sql->len, sql->cap - sql->len, fmt, ap);
        sql->len += (size_t)add;
    }
    va_end(ap);
}

/* ------------------------------------------------------------------------ */
/* Bound values                                                              */
/* ------------------------------------------------------------------------ */

typedef enum search_bind_kind { BIND_INT = 0, BIND_TEXT } search_bind_kind;

typedef struct search_bind {
    search_bind_kind kind;
    long long integer;
    const char *text;
} search_bind;

#define SEARCH_MAX_BINDS 128

/* Record a bound value and return its 1-based SQL parameter number. */
static int bind_int(search_bind *binds, int *count, long long value) {
    if (*count >= SEARCH_MAX_BINDS) return 0;
    binds[*count].kind = BIND_INT;
    binds[*count].integer = value;
    binds[*count].text = NULL;
    (*count)++;
    return *count;
}

static int bind_text(search_bind *binds, int *count, const char *value) {
    if (*count >= SEARCH_MAX_BINDS) return 0;
    binds[*count].kind = BIND_TEXT;
    binds[*count].integer = 0;
    binds[*count].text = value;
    (*count)++;
    return *count;
}

static void apply_binds(sqlite3_stmt *stmt, const search_bind *binds, int count) {
    for (int i = 0; i < count; i++) {
        if (binds[i].kind == BIND_INT) {
            sqlite3_bind_int64(stmt, i + 1, binds[i].integer);
        } else {
            sqlite3_bind_text(stmt, i + 1, binds[i].text ? binds[i].text : "", -1, SQLITE_TRANSIENT);
        }
    }
}

/* ------------------------------------------------------------------------ */
/* Shared SQL pieces                                                         */
/* ------------------------------------------------------------------------ */

static const char g_book_select[] =
    "SELECT b.id, COALESCE(b.category_id, 0), b.filename, b.rel_path, b.format, "
    "       b.missing_at IS NOT NULL, COALESCE(b.title, ''), "
    "       COALESCE(b.cover_path, ''), COALESCE(b.cover_kind, ''), "
    "       COALESCE((SELECT a.name FROM book_authors ba "
    "                 JOIN authors a ON a.id = ba.author_id "
    "                 WHERE ba.book_id = b.id "
    "                 ORDER BY ba.position, a.name LIMIT 1), ''), "
    "       COALESCE(b.pub_year, 0), COALESCE(p.name, ''), COALESCE(b.added_at, '') ";

static const char g_from_base[] =
    "FROM books b "
    "LEFT JOIN publishers p ON p.id = b.publisher_id "
    "LEFT JOIN categories c ON c.id = b.category_id "
    "LEFT JOIN reading_progress rp ON rp.book_id = b.id "
    "WHERE COALESCE(b.hidden, 0) = 0 ";

/* Append the text AND filter conditions. Returns false for an invalid filter
 * value (the caller reports MKT_ERR_IO). */
static bool append_filters(search_sql *sql, const mkt_book_query *query,
                           search_bind *binds, int *bind_count) {
    int p;
    if (query->category_id == -1) {
        sql_append(sql, " AND b.category_id IS NULL");
    } else if (query->category_id > 0) {
        p = bind_int(binds, bind_count, query->category_id);
        sql_appendf(sql, " AND b.category_id = ?%d", p);
    }
    if (query->author_id > 0) {
        p = bind_int(binds, bind_count, query->author_id);
        sql_appendf(sql,
            " AND EXISTS (SELECT 1 FROM book_authors fba WHERE fba.book_id = b.id "
            "AND fba.author_id = ?%d)", p);
    }
    if (query->publisher_id > 0) {
        p = bind_int(binds, bind_count, query->publisher_id);
        sql_appendf(sql, " AND b.publisher_id = ?%d", p);
    }
    if (query->tag_id > 0) {
        p = bind_int(binds, bind_count, query->tag_id);
        sql_appendf(sql,
            " AND EXISTS (SELECT 1 FROM book_tags fbt WHERE fbt.book_id = b.id "
            "AND fbt.tag_id = ?%d)", p);
    }
    if (query->collection_id > 0) {
        p = bind_int(binds, bind_count, query->collection_id);
        sql_appendf(sql,
            " AND EXISTS (SELECT 1 FROM collection_books fcb WHERE fcb.book_id = b.id "
            "AND fcb.collection_id = ?%d)", p);
    }
    if (query->format >= 0) {
        static const char *const formats[4] = { "pdf", "doc", "docx", "epub" };
        if (query->format > 3) return false;
        p = bind_text(binds, bind_count, formats[query->format]);
        sql_appendf(sql, " AND b.format = ?%d", p);
    }
    if (query->year != 0) {
        if (query->year < 0 || query->year > 9999) return false;
        p = bind_int(binds, bind_count, query->year);
        sql_appendf(sql, " AND b.pub_year = ?%d", p);
    }
    if (query->country[0] != '\0') {
        p = bind_text(binds, bind_count, query->country);
        sql_appendf(sql, " AND b.country = ?%d COLLATE NOCASE", p);
    }
    if (query->reading_status != MKT_READING_STATUS_ANY) {
        const char *key = mkt_reading_status_key(query->reading_status);
        if (query->reading_status == MKT_READING_STATUS_UNSET) {
            sql_append(sql, " AND rp.status IS NULL");
        } else if (key) {
            p = bind_text(binds, bind_count, key);
            sql_appendf(sql, " AND rp.status = ?%d", p);
        } else {
            return false;
        }
    }
    if (query->progress != MKT_PROGRESS_ANY) {
        /* Complete takes priority over status: status completed or 100%.
         * In progress: not complete and (percent > 0 or currently reading).
         * Not started is everything else, including books with no row. */
        static const char complete[] =
            "(COALESCE(rp.status, '') = 'completed' OR COALESCE(rp.percent, 0) >= 100)";
        static const char active[] =
            "(COALESCE(rp.percent, 0) > 0 OR COALESCE(rp.status, '') = 'currently_reading')";
        switch (query->progress) {
        case MKT_PROGRESS_COMPLETE:
            sql_appendf(sql, " AND %s", complete);
            break;
        case MKT_PROGRESS_IN_PROGRESS:
            sql_appendf(sql, " AND NOT %s AND %s", complete, active);
            break;
        case MKT_PROGRESS_NOT_STARTED:
            sql_appendf(sql, " AND NOT %s AND NOT %s", complete, active);
            break;
        default:
            return false;
        }
    }
    if (*bind_count >= SEARCH_MAX_BINDS) return false;
    return true;
}

/* ------------------------------------------------------------------------ */
/* Result rows                                                               */
/* ------------------------------------------------------------------------ */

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

static bool result_push(mkt_book_list *list, const mkt_book_list_item *item) {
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

static mkt_error run_book_query(mkt_db *db, search_sql *sql, const search_bind *binds,
                                int bind_count, mkt_book_list *out) {
    if (sql->oom || !sql->data) return MKT_ERR_IO;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, sql->data, &stmt) != MKT_OK) return MKT_ERR_IO;
    apply_binds(stmt, binds, bind_count);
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
        if (!result_push(out, &item)) {
            err = MKT_ERR_MEMORY;
            break;
        }
    }
    if (rc != SQLITE_DONE && err == MKT_OK) err = MKT_ERR_IO;
    sqlite3_finalize(stmt);
    if (err != MKT_OK) mkt_book_list_free(out);
    return err;
}

/* ------------------------------------------------------------------------ */
/* Query execution                                                           */
/* ------------------------------------------------------------------------ */

static bool fts5_available(mkt_db *db) {
    if (sqlite3_compileoption_used("ENABLE_FTS5") <= 0) return false;
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "SELECT 1 FROM books_fts LIMIT 1;", &stmt) != MKT_OK) return false;
    sqlite3_finalize(stmt);
    return true;
}

static mkt_error run_fts_query(mkt_db *db, const mkt_book_query *query, mkt_book_list *out) {
    char match_expr[1200];
    if (!mkt_search_build_match(query->text, match_expr, sizeof match_expr)) return MKT_ERR_IO;
    char exact[MKT_SEARCH_TEXT_CAP];
    if (!mkt_search_trim(query->text, exact, sizeof exact)) return MKT_ERR_IO;

    search_bind binds[SEARCH_MAX_BINDS];
    int bind_count = 0;
    search_sql sql = { 0 };
    int match_param = bind_text(binds, &bind_count, match_expr);
    sql_appendf(&sql, "%sFROM books b JOIN books_fts ON books_fts.rowid = b.id "
                      "LEFT JOIN publishers p ON p.id = b.publisher_id "
                      "LEFT JOIN reading_progress rp ON rp.book_id = b.id "
                      "WHERE COALESCE(b.hidden, 0) = 0 AND books_fts MATCH ?%d",
                g_book_select, match_param);
    if (!append_filters(&sql, query, binds, &bind_count)) {
        sql_free(&sql);
        return MKT_ERR_IO;
    }
    int exact_param = bind_text(binds, &bind_count, exact);
    /* bm25 weights follow the books_fts column order: title, filename,
     * authors, publisher, tags, category, description, identifiers, country,
     * year, collection. Lower (more negative) bm25 scores rank higher. */
    sql_appendf(&sql,
        " ORDER BY (COALESCE(b.title, '') = ?%d COLLATE NOCASE) DESC, "
        "bm25(books_fts, 10.0, 3.0, 6.0, 2.0, 5.0, 1.5, 1.0, 2.0, 1.5, 1.0, 2.0), "
        "COALESCE(b.title, '') COLLATE NOCASE, b.filename COLLATE NOCASE, b.id;",
        exact_param);
    mkt_error err = run_book_query(db, &sql, binds, bind_count, out);
    sql_free(&sql);
    return err;
}

/* Every token must match at least one searchable field (AND across tokens,
 * OR across fields). One bound pattern per token is reused in all fields. */
static bool append_like_token_condition(search_sql *sql, const char *param) {
    sql_appendf(sql,
        "(COALESCE(b.title, '') LIKE ?%s ESCAPE '\\' "
        "OR b.filename LIKE ?%s ESCAPE '\\' "
        "OR EXISTS (SELECT 1 FROM book_authors ba JOIN authors a ON a.id = ba.author_id "
        "           WHERE ba.book_id = b.id AND a.name LIKE ?%s ESCAPE '\\') "
        "OR COALESCE(p.name, '') LIKE ?%s ESCAPE '\\' "
        "OR EXISTS (SELECT 1 FROM book_tags bt JOIN tags t ON t.id = bt.tag_id "
        "           WHERE bt.book_id = b.id AND t.name LIKE ?%s ESCAPE '\\') "
        "OR COALESCE(c.rel_path, '') LIKE ?%s ESCAPE '\\' "
        "OR COALESCE(b.description, '') LIKE ?%s ESCAPE '\\' "
        "OR COALESCE(b.identifiers, '') LIKE ?%s ESCAPE '\\' "
        "OR COALESCE(b.country, '') LIKE ?%s ESCAPE '\\' "
        "OR COALESCE(CAST(b.pub_year AS TEXT), '') LIKE ?%s ESCAPE '\\' "
        "OR EXISTS (SELECT 1 FROM collection_books cb JOIN collections col ON col.id = cb.collection_id "
        "           WHERE cb.book_id = b.id AND col.name LIKE ?%s ESCAPE '\\'))",
        param, param, param, param, param, param, param, param, param, param, param);
    return true;
}

static mkt_error run_like_query(mkt_db *db, const mkt_book_query *query,
                                const mkt_search_token *tokens, size_t token_count,
                                mkt_book_list *out, bool loose) {
    search_bind binds[SEARCH_MAX_BINDS];
    int bind_count = 0;
    char patterns[MKT_SEARCH_MAX_TOKENS][MKT_SEARCH_TOKEN_CAP * 2 + 4];
    search_sql sql = { 0 };

    sql_appendf(&sql, "%s%s", g_book_select, g_from_base);
    if (token_count > 0) {
        if (!loose) {
            for (size_t i = 0; i < token_count; i++) {
                char escaped[MKT_SEARCH_TOKEN_CAP * 2 + 4];
                if (!mkt_search_like_escape(tokens[i].text, escaped, sizeof escaped)) {
                    sql_free(&sql);
                    return MKT_ERR_IO;
                }
                snprintf(patterns[i], sizeof patterns[i], "%%%s%%", escaped);
                int p = bind_text(binds, &bind_count, patterns[i]);
                if (p == 0) {
                    sql_free(&sql);
                    return MKT_ERR_IO;
                }
                char param[16];
                snprintf(param, sizeof param, "%d", p);
                sql_append(&sql, " AND ");
                if (!append_like_token_condition(&sql, param)) {
                    sql_free(&sql);
                    return MKT_ERR_IO;
                }
            }
        } else {
            sql_append(&sql, " AND (");
            for (size_t i = 0; i < token_count; i++) {
                char escaped[MKT_SEARCH_TOKEN_CAP * 2 + 4];
                if (!mkt_search_like_escape(tokens[i].text, escaped, sizeof escaped)) {
                    sql_free(&sql);
                    return MKT_ERR_IO;
                }
                snprintf(patterns[i], sizeof patterns[i], "%%%s%%", escaped);
                int p = bind_text(binds, &bind_count, patterns[i]);
                if (p == 0) {
                    sql_free(&sql);
                    return MKT_ERR_IO;
                }
                char param[16];
                snprintf(param, sizeof param, "%d", p);
                if (i > 0) sql_append(&sql, " OR ");
                if (!append_like_token_condition(&sql, param)) {
                    sql_free(&sql);
                    return MKT_ERR_IO;
                }
            }
            sql_append(&sql, ")");
        }
    }
    if (!append_filters(&sql, query, binds, &bind_count)) {
        sql_free(&sql);
        return MKT_ERR_IO;
    }

    if (token_count > 0) {
        char exact[MKT_SEARCH_TEXT_CAP];
        char escaped[MKT_SEARCH_TEXT_CAP * 2 + 4];
        char prefix[MKT_SEARCH_TEXT_CAP * 2 + 8];
        char contains[MKT_SEARCH_TEXT_CAP * 2 + 8];
        if (!mkt_search_trim(query->text, exact, sizeof exact) ||
            !mkt_search_like_escape(exact, escaped, sizeof escaped)) {
            sql_free(&sql);
            return MKT_ERR_IO;
        }
        snprintf(prefix, sizeof prefix, "%s%%", escaped);
        snprintf(contains, sizeof contains, "%%%s%%", escaped);
        int p_exact = bind_text(binds, &bind_count, exact);
        int p_prefix = bind_text(binds, &bind_count, prefix);
        int p_contains = bind_text(binds, &bind_count, contains);
        if (!p_exact || !p_prefix || !p_contains) {
            sql_free(&sql);
            return MKT_ERR_IO;
        }
        /* Ranking: exact title, title prefix, title substring, then
         * other matching fields, then a stable alphabetical order. */
        sql_appendf(&sql,
            " ORDER BY CASE "
            "WHEN COALESCE(b.title, '') = ?%d COLLATE NOCASE THEN 0 "
            "WHEN COALESCE(b.title, '') LIKE ?%d ESCAPE '\\' THEN 1 "
            "WHEN COALESCE(b.title, '') LIKE ?%d ESCAPE '\\' THEN 2 "
            "WHEN b.filename LIKE ?%d ESCAPE '\\' "
            "  OR COALESCE(p.name, '') LIKE ?%d ESCAPE '\\' "
            "  OR EXISTS (SELECT 1 FROM book_authors ba JOIN authors a ON a.id = ba.author_id "
            "             WHERE ba.book_id = b.id AND a.name LIKE ?%d ESCAPE '\\') "
            "  THEN 3 "
            "ELSE 4 END, "
            "COALESCE(b.title, '') COLLATE NOCASE, b.filename COLLATE NOCASE, b.id;",
            p_exact, p_prefix, p_contains, p_contains, p_contains, p_contains);
    } else {
        sql_append(&sql, " ORDER BY b.filename COLLATE NOCASE, b.id;");
    }
    mkt_error err = run_book_query(db, &sql, binds, bind_count, out);
    sql_free(&sql);
    return err;
}

static bool query_values_valid(const mkt_book_query *query) {
    /* Require NUL termination inside the fixed buffers so a caller cannot
     * hand over an unterminated string. */
    if (!memchr(query->text, '\0', sizeof query->text)) return false;
    if (!memchr(query->country, '\0', sizeof query->country)) return false;
    if (query->category_id < -1) return false;
    if (query->author_id < 0 || query->publisher_id < 0 ||
        query->tag_id < 0 || query->collection_id < 0) return false;
    if (query->format < -1 || query->format > 3) return false;
    if (query->year < 0 || query->year > 9999) return false;
    if (query->reading_status < MKT_READING_STATUS_ANY ||
        query->reading_status >= MKT_READING_STATUS_COUNT) return false;
    if (query->progress < MKT_PROGRESS_ANY || query->progress > MKT_PROGRESS_COMPLETE) {
        return false;
    }
    return true;
}

mkt_error mkt_repo_search_books(mkt_db *db, const mkt_book_query *query,
                                mkt_book_list *out, mkt_search_info *info) {
    if (!db || !db->handle || !query || !out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    if (info) memset(info, 0, sizeof *info);
    if (!query_values_valid(query)) return MKT_ERR_IO;

    mkt_search_token tokens[MKT_SEARCH_MAX_TOKENS];
    size_t token_count = mkt_search_tokenize(query->text, tokens, MKT_SEARCH_MAX_TOKENS);

    /* A single token of one or two characters cannot make good use of word
     * prefixes; substring LIKE finds it anywhere in the searchable fields. */
    bool short_query = token_count == 1 && mkt_search_utf8_length(tokens[0].text) <= 2;

    if (token_count > 0 && !short_query && fts5_available(db)) {
        mkt_error err = run_fts_query(db, query, out);
        if (err == MKT_OK) {
            if (info) {
                info->method = MKT_SEARCH_METHOD_FTS5;
                info->used_fts = true;
            }
            return MKT_OK;
        }
        /* An FTS failure never leaves the user without results: run the same
         * query through LIKE and report the fallback. */
        mkt_book_list_free(out);
        err = run_like_query(db, query, tokens, token_count, out, false);
        if (err == MKT_OK && out->count == 0 && token_count > 1) {
            mkt_book_list_free(out);
            err = run_like_query(db, query, tokens, token_count, out, true);
        }
        if (err == MKT_OK && info) {
            info->method = MKT_SEARCH_METHOD_LIKE_FALLBACK;
            info->fallback_like = true;
        }
        return err;
    }

    mkt_error err = run_like_query(db, query, tokens, token_count, out, false);
    if (err == MKT_OK && out->count == 0 && token_count > 1) {
        mkt_book_list_free(out);
        err = run_like_query(db, query, tokens, token_count, out, true);
    }
    if (err == MKT_OK && info) {
        if (token_count == 0) {
            info->method = MKT_SEARCH_METHOD_NONE;
        } else {
            info->method = short_query ? MKT_SEARCH_METHOD_LIKE
                                       : MKT_SEARCH_METHOD_LIKE_FALLBACK;
            info->fallback_like = !short_query;
        }
    }
    return err;
}

/* ------------------------------------------------------------------------ */
/* Filter choices                                                            */
/* ------------------------------------------------------------------------ */

static void option_list_free(mkt_filter_option_list *list) {
    if (!list) return;
    free(list->items);
    memset(list, 0, sizeof *list);
}

void mkt_search_options_free(mkt_search_options *options) {
    if (!options) return;
    option_list_free(&options->authors);
    option_list_free(&options->publishers);
    option_list_free(&options->tags);
    option_list_free(&options->collections);
    option_list_free(&options->years);
    option_list_free(&options->countries);
    memset(options, 0, sizeof *options);
}

static bool option_push(mkt_filter_option_list *list, long long id, const char *label, int count) {
    if (list->count == list->cap) {
        size_t next = list->cap ? list->cap * 2 : 32;
        mkt_filter_option *items = realloc(list->items, next * sizeof *items);
        if (!items) return false;
        list->items = items;
        list->cap = next;
    }
    mkt_filter_option *item = &list->items[list->count];
    memset(item, 0, sizeof *item);
    item->id = id;
    item->count = count;
    snprintf(item->label, sizeof item->label, "%s", label ? label : "");
    list->count++;
    return true;
}

static mkt_error load_option_list(mkt_db *db, const char *sql, mkt_filter_option_list *out) {
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, sql, &stmt) != MKT_OK) return MKT_ERR_IO;
    mkt_error err = MKT_OK;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        long long id = sqlite3_column_int64(stmt, 0);
        const unsigned char *label = sqlite3_column_text(stmt, 1);
        int count = sqlite3_column_count(stmt) >= 3 ? sqlite3_column_int(stmt, 2) : 0;
        if (!option_push(out, id, label ? (const char *)label : "", count)) {
            err = MKT_ERR_MEMORY;
            break;
        }
    }
    if (rc != SQLITE_DONE && err == MKT_OK) err = MKT_ERR_IO;
    sqlite3_finalize(stmt);
    if (err != MKT_OK) option_list_free(out);
    return err;
}

mkt_error mkt_repo_search_options(mkt_db *db, mkt_search_options *out) {
    if (!db || !db->handle || !out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    static const char *const queries[] = {
        /* authors */
        "SELECT a.id, a.name, "
        "  (SELECT COUNT(*) FROM book_authors ba JOIN books b ON b.id = ba.book_id "
        "   WHERE ba.author_id = a.id AND COALESCE(b.hidden, 0) = 0) "
        "FROM authors a "
        "WHERE EXISTS (SELECT 1 FROM book_authors ba JOIN books b ON b.id = ba.book_id "
        "              WHERE ba.author_id = a.id AND COALESCE(b.hidden, 0) = 0) "
        "ORDER BY a.name COLLATE NOCASE, a.id;",
        /* publishers */
        "SELECT p.id, p.name, "
        "  (SELECT COUNT(*) FROM books b WHERE b.publisher_id = p.id "
        "   AND COALESCE(b.hidden, 0) = 0) "
        "FROM publishers p "
        "WHERE EXISTS (SELECT 1 FROM books b WHERE b.publisher_id = p.id "
        "              AND COALESCE(b.hidden, 0) = 0) "
        "ORDER BY p.name COLLATE NOCASE, p.id;",
        /* tags */
        "SELECT t.id, t.name, "
        "  (SELECT COUNT(*) FROM book_tags bt JOIN books b ON b.id = bt.book_id "
        "   WHERE bt.tag_id = t.id AND COALESCE(b.hidden, 0) = 0) "
        "FROM tags t "
        "WHERE EXISTS (SELECT 1 FROM book_tags bt JOIN books b ON b.id = bt.book_id "
        "              WHERE bt.tag_id = t.id AND COALESCE(b.hidden, 0) = 0) "
        "ORDER BY t.name COLLATE NOCASE, t.id;",
        /* collections */
        "SELECT col.id, col.name, "
        "  (SELECT COUNT(*) FROM collection_books cb JOIN books b ON b.id = cb.book_id "
        "   WHERE cb.collection_id = col.id AND COALESCE(b.hidden, 0) = 0) "
        "FROM collections col "
        "WHERE EXISTS (SELECT 1 FROM collection_books cb JOIN books b ON b.id = cb.book_id "
        "              WHERE cb.collection_id = col.id AND COALESCE(b.hidden, 0) = 0) "
        "ORDER BY col.name COLLATE NOCASE, col.id;",
        /* publication years */
        "SELECT pub_year, CAST(pub_year AS TEXT), COUNT(*) FROM books "
        "WHERE COALESCE(hidden, 0) = 0 AND pub_year IS NOT NULL AND pub_year > 0 "
        "GROUP BY pub_year ORDER BY pub_year;",
        /* countries */
        "SELECT 0, country, COUNT(*) FROM books "
        "WHERE COALESCE(hidden, 0) = 0 AND country IS NOT NULL AND country <> '' "
        "GROUP BY country ORDER BY country COLLATE NOCASE;"
    };
    mkt_filter_option_list *lists[] = {
        &out->authors, &out->publishers, &out->tags,
        &out->collections, &out->years, &out->countries
    };
    for (size_t i = 0; i < sizeof queries / sizeof queries[0]; i++) {
        mkt_error err = load_option_list(db, queries[i], lists[i]);
        if (err != MKT_OK) {
            mkt_search_options_free(out);
            return err;
        }
    }
    return MKT_OK;
}
