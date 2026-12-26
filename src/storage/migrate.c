#include "storage/migrate.h"

#include "platform/data_dir.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Schema v1: initial library schema. See docs/architecture.md section 6. */
static const char g_migration_1[] =
    "CREATE TABLE settings (\n"
    "  key TEXT PRIMARY KEY,\n"
    "  value TEXT\n"
    ");\n"
    "CREATE TABLE categories (\n"
    "  id INTEGER PRIMARY KEY,\n"
    "  parent_id INTEGER REFERENCES categories(id) ON DELETE RESTRICT,\n"
    "  name TEXT NOT NULL,\n"
    "  rel_path TEXT NOT NULL UNIQUE,\n"
    "  rel_path_key TEXT NOT NULL UNIQUE,\n"
    "  created_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now')),\n"
    "  updated_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now'))\n"
    ");\n"
    "CREATE INDEX idx_categories_parent ON categories(parent_id);\n"
    "CREATE TABLE authors (\n"
    "  id INTEGER PRIMARY KEY,\n"
    "  name TEXT NOT NULL,\n"
    "  name_key TEXT NOT NULL UNIQUE COLLATE NOCASE\n"
    ");\n"
    "CREATE TABLE publishers (\n"
    "  id INTEGER PRIMARY KEY,\n"
    "  name TEXT NOT NULL,\n"
    "  name_key TEXT NOT NULL UNIQUE COLLATE NOCASE\n"
    ");\n"
    "CREATE TABLE books (\n"
    "  id INTEGER PRIMARY KEY,\n"
    "  category_id INTEGER REFERENCES categories(id) ON DELETE SET NULL,\n"
    "  filename TEXT NOT NULL,\n"
    "  rel_path TEXT NOT NULL UNIQUE,\n"
    "  rel_path_key TEXT NOT NULL UNIQUE,\n"
    "  format TEXT NOT NULL CHECK (format IN ('pdf','doc','docx','epub')),\n"
    "  file_size INTEGER,\n"
    "  mtime_ns INTEGER,\n"
    "  content_hash TEXT,\n"
    "  missing_at TEXT,\n"
    "  added_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now')),\n"
    "  updated_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now')),\n"
    "  last_opened_at TEXT,\n"
    "  title TEXT,\n"
    "  title_key TEXT,\n"
    "  title_source TEXT CHECK (title_source IS NULL OR title_source IN ('document','user','filename')),\n"
    "  publisher_id INTEGER REFERENCES publishers(id) ON DELETE SET NULL,\n"
    "  pub_year INTEGER CHECK (pub_year IS NULL OR (pub_year BETWEEN 1 AND 9999)),\n"
    "  country TEXT,\n"
    "  language TEXT,\n"
    "  identifiers TEXT,\n"
    "  description TEXT,\n"
    "  raw_metadata TEXT,\n"
    "  cover_path TEXT,\n"
    "  cover_kind TEXT CHECK (cover_kind IS NULL OR cover_kind IN ('extracted','generated','custom')),\n"
    "  metadata_checked_at TEXT\n"
    ");\n"
    "CREATE INDEX idx_books_category ON books(category_id);\n"
    "CREATE INDEX idx_books_format ON books(format);\n"
    "CREATE INDEX idx_books_pub_year ON books(pub_year);\n"
    "CREATE INDEX idx_books_country ON books(country);\n"
    "CREATE INDEX idx_books_title_key ON books(title_key);\n"
    "CREATE INDEX idx_books_publisher ON books(publisher_id);\n"
    "CREATE INDEX idx_books_missing ON books(missing_at);\n"
    "CREATE TABLE book_authors (\n"
    "  book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,\n"
    "  author_id INTEGER NOT NULL REFERENCES authors(id) ON DELETE CASCADE,\n"
    "  position INTEGER NOT NULL DEFAULT 0,\n"
    "  PRIMARY KEY (book_id, author_id)\n"
    ");\n"
    "CREATE INDEX idx_book_authors_author ON book_authors(author_id);\n"
    "CREATE TABLE tags (\n"
    "  id INTEGER PRIMARY KEY,\n"
    "  name TEXT NOT NULL,\n"
    "  name_key TEXT NOT NULL UNIQUE COLLATE NOCASE\n"
    ");\n"
    "CREATE TABLE book_tags (\n"
    "  book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,\n"
    "  tag_id INTEGER NOT NULL REFERENCES tags(id) ON DELETE CASCADE,\n"
    "  PRIMARY KEY (book_id, tag_id)\n"
    ");\n"
    "CREATE INDEX idx_book_tags_tag ON book_tags(tag_id);\n"
    "CREATE TABLE collections (\n"
    "  id INTEGER PRIMARY KEY,\n"
    "  name TEXT NOT NULL,\n"
    "  name_key TEXT NOT NULL UNIQUE COLLATE NOCASE,\n"
    "  description TEXT,\n"
    "  created_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now'))\n"
    ");\n"
    "CREATE TABLE collection_books (\n"
    "  collection_id INTEGER NOT NULL REFERENCES collections(id) ON DELETE CASCADE,\n"
    "  book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,\n"
    "  added_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now')),\n"
    "  PRIMARY KEY (collection_id, book_id)\n"
    ");\n"
    "CREATE INDEX idx_collection_books_book ON collection_books(book_id);\n"
    "CREATE TABLE reading_lists (\n"
    "  id INTEGER PRIMARY KEY,\n"
    "  name TEXT NOT NULL,\n"
    "  name_key TEXT NOT NULL UNIQUE COLLATE NOCASE,\n"
    "  description TEXT,\n"
    "  created_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now'))\n"
    ");\n"
    "CREATE TABLE reading_list_books (\n"
    "  list_id INTEGER NOT NULL REFERENCES reading_lists(id) ON DELETE CASCADE,\n"
    "  book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,\n"
    "  position INTEGER NOT NULL DEFAULT 0,\n"
    "  priority INTEGER NOT NULL DEFAULT 0,\n"
    "  added_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now')),\n"
    "  PRIMARY KEY (list_id, book_id)\n"
    ");\n"
    "CREATE INDEX idx_reading_list_books_book ON reading_list_books(book_id);\n"
    "CREATE TABLE reading_progress (\n"
    "  book_id INTEGER PRIMARY KEY REFERENCES books(id) ON DELETE CASCADE,\n"
    "  status TEXT CHECK (status IS NULL OR status IN ('must_read','want_to_read','currently_reading','paused','completed','dropped')),\n"
    "  position_kind TEXT CHECK (position_kind IS NULL OR position_kind IN ('page','chapter','percent')),\n"
    "  page INTEGER,\n"
    "  total_pages INTEGER,\n"
    "  chapter TEXT,\n"
    "  percent REAL CHECK (percent IS NULL OR (percent >= 0 AND percent <= 100)),\n"
    "  started_at TEXT,\n"
    "  last_read_at TEXT,\n"
    "  completed_at TEXT\n"
    ");\n"
    "CREATE INDEX idx_reading_progress_status ON reading_progress(status);\n"
    "CREATE TABLE notes (\n"
    "  id INTEGER PRIMARY KEY,\n"
    "  book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,\n"
    "  title TEXT,\n"
    "  body TEXT,\n"
    "  page INTEGER,\n"
    "  chapter TEXT,\n"
    "  position_label TEXT,\n"
    "  created_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now')),\n"
    "  updated_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now'))\n"
    ");\n"
    "CREATE INDEX idx_notes_book ON notes(book_id);\n"
    "CREATE TABLE scan_errors (\n"
    "  id INTEGER PRIMARY KEY,\n"
    "  rel_path TEXT,\n"
    "  message TEXT NOT NULL,\n"
    "  occurred_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now'))\n"
    ");\n";
    /* Search tables (books_fts and its maintenance triggers) are created by
     * migration v4, which checks FTS5 availability and falls back to LIKE
     * search when the SQLite build has no FTS5 module. See T13. */

/* Schema v2: hidden flag for books removed from the library. The file stays
 * on disk and the scanner keeps ignoring it until the user adds it again. */
static const char g_migration_2[] =
    "ALTER TABLE books ADD COLUMN hidden INTEGER NOT NULL DEFAULT 0;\n"
    "CREATE INDEX idx_books_hidden ON books(hidden);\n";

/* Schema v3: user-edited app metadata flags. The books table already holds
 * the metadata values; user_fields marks which ones were edited in the app so
 * rescans do not overwrite them with document values. See repo_books.h. */
static const char g_migration_3[] =
    "ALTER TABLE books ADD COLUMN user_fields INTEGER NOT NULL DEFAULT 0;\n";

/* Schema v5: document page count when the format exposes one. */
static const char g_migration_5[] =
    "ALTER TABLE books ADD COLUMN page_count INTEGER;\n";

/* Schema v4: full-text search index and its maintenance triggers (T13).
 * Created at runtime so a SQLite build without FTS5 skips the virtual table
 * and triggers; repositories then use the documented LIKE fallback. */
typedef struct mkt_mig_buf {
    char *data;
    size_t len;
    size_t cap;
} mkt_mig_buf;

static bool mig_buf_append(mkt_mig_buf *b, const char *text) {
    size_t add = strlen(text);
    if (b->len + add + 1 > b->cap) {
        size_t next = b->cap ? b->cap : 4096;
        while (next < b->len + add + 1) next *= 2;
        char *grown = realloc(b->data, next);
        if (!grown) return false;
        b->data = grown;
        b->cap = next;
    }
    memcpy(b->data + b->len, text, add);
    b->len += add;
    b->data[b->len] = '\0';
    return true;
}

/* Columns indexed by books_fts, in order. bm25 weights in repo_search.c use
 * the same order. */
static const char g_fts_index_columns[] =
    "title, filename, authors, publisher, tags, category, "
    "description, identifiers, country, year, collection";

static const char g_fts_select_prefix[] =
    "SELECT b.id, COALESCE(b.title, ''), b.filename, "
    "COALESCE((SELECT group_concat(a.name, ' ') FROM book_authors ba "
    "  JOIN authors a ON a.id = ba.author_id WHERE ba.book_id = b.id), ''), "
    "COALESCE((SELECT p.name FROM publishers p WHERE p.id = b.publisher_id), ''), "
    "COALESCE((SELECT group_concat(t.name, ' ') FROM book_tags bt "
    "  JOIN tags t ON t.id = bt.tag_id WHERE bt.book_id = b.id), ''), "
    "COALESCE((SELECT c.rel_path FROM categories c WHERE c.id = b.category_id), ''), "
    "COALESCE(b.description, ''), COALESCE(b.identifiers, ''), "
    "COALESCE(b.country, ''), COALESCE(CAST(b.pub_year AS TEXT), ''), "
    "COALESCE((SELECT group_concat(col.name, ' ') FROM collection_books cb "
    "  JOIN collections col ON col.id = cb.collection_id WHERE cb.book_id = b.id), '') "
    "FROM books b WHERE ";

/* Append a trigger that re-indexes the books selected by cond. cond may use
 * OLD/NEW of the table that fired the trigger. */
static bool mig_append_reindex_trigger(mkt_mig_buf *b, const char *name,
                                       const char *timing_event, const char *cond) {
    char head[4096];
    snprintf(head, sizeof head,
             "CREATE TRIGGER %s %s BEGIN\n"
             "  DELETE FROM books_fts WHERE rowid IN (SELECT b.id FROM books b WHERE %s);\n"
             "  INSERT INTO books_fts(rowid, %s) %s%s;\n"
             "END;\n",
             name, timing_event, cond, g_fts_index_columns,
             g_fts_select_prefix, cond);
    return mig_buf_append(b, head);
}

static char *build_migration_4(void) {
    mkt_mig_buf b;
    memset(&b, 0, sizeof b);
    if (!mig_buf_append(&b, "DROP TABLE IF EXISTS books_fts;\n")) {
        free(b.data);
        return NULL;
    }
    if (sqlite3_compileoption_used("ENABLE_FTS5") <= 0) {
        /* No FTS5 in this SQLite build: repositories fall back to LIKE. */
        return b.data;
    }
    if (!mig_buf_append(&b,
            "CREATE VIRTUAL TABLE books_fts USING fts5(\n"
            "  title, filename, authors, publisher, tags, category,\n"
            "  description, identifiers, country, year, collection,\n"
            "  tokenize='unicode61 remove_diacritics 2',\n"
            "  prefix='2 3'\n"
            ");\n")) {
        free(b.data);
        return NULL;
    }
    /* Index books that exist before the search migration runs. */
    {
        char rebuild[2400];
        snprintf(rebuild, sizeof rebuild,
                 "INSERT INTO books_fts(rowid, %s) %s1 = 1;\n",
                 g_fts_index_columns, g_fts_select_prefix);
        if (!mig_buf_append(&b, rebuild)) {
            free(b.data);
            return NULL;
        }
    }

    /* Book rows: insert and the columns that feed the index. */
    bool ok = true;
    ok = ok && mig_append_reindex_trigger(&b, "books_fts_books_ai",
        "AFTER INSERT ON books FOR EACH ROW", "b.id = new.id");
    ok = ok && mig_append_reindex_trigger(&b, "books_fts_books_au",
        "AFTER UPDATE OF title, filename, publisher_id, category_id, description, "
        "identifiers, country, pub_year ON books FOR EACH ROW", "b.id = new.id");
    if (ok) {
        ok = mig_buf_append(&b,
            "CREATE TRIGGER books_fts_books_ad AFTER DELETE ON books FOR EACH ROW BEGIN\n"
            "  DELETE FROM books_fts WHERE rowid = old.id;\n"
            "END;\n");
    }

    /* Author, tag, and collection links. */
    ok = ok && mig_append_reindex_trigger(&b, "books_fts_book_authors_ai",
        "AFTER INSERT ON book_authors FOR EACH ROW", "b.id = new.book_id");
    ok = ok && mig_append_reindex_trigger(&b, "books_fts_book_authors_ad",
        "AFTER DELETE ON book_authors FOR EACH ROW", "b.id = old.book_id");
    ok = ok && mig_append_reindex_trigger(&b, "books_fts_book_authors_au",
        "AFTER UPDATE OF book_id, author_id ON book_authors FOR EACH ROW",
        "(b.id = old.book_id OR b.id = new.book_id)");
    ok = ok && mig_append_reindex_trigger(&b, "books_fts_book_tags_ai",
        "AFTER INSERT ON book_tags FOR EACH ROW", "b.id = new.book_id");
    ok = ok && mig_append_reindex_trigger(&b, "books_fts_book_tags_ad",
        "AFTER DELETE ON book_tags FOR EACH ROW", "b.id = old.book_id");
    ok = ok && mig_append_reindex_trigger(&b, "books_fts_book_tags_au",
        "AFTER UPDATE OF book_id, tag_id ON book_tags FOR EACH ROW",
        "(b.id = old.book_id OR b.id = new.book_id)");
    ok = ok && mig_append_reindex_trigger(&b, "books_fts_collection_books_ai",
        "AFTER INSERT ON collection_books FOR EACH ROW", "b.id = new.book_id");
    ok = ok && mig_append_reindex_trigger(&b, "books_fts_collection_books_ad",
        "AFTER DELETE ON collection_books FOR EACH ROW", "b.id = old.book_id");
    ok = ok && mig_append_reindex_trigger(&b, "books_fts_collection_books_au",
        "AFTER UPDATE OF collection_id, book_id ON collection_books FOR EACH ROW",
        "(b.id = old.book_id OR b.id = new.book_id)");

    /* Renamed entities whose names are part of the index. */
    ok = ok && mig_append_reindex_trigger(&b, "books_fts_authors_au",
        "AFTER UPDATE OF name ON authors FOR EACH ROW",
        "b.id IN (SELECT book_id FROM book_authors WHERE author_id = new.id)");
    ok = ok && mig_append_reindex_trigger(&b, "books_fts_publishers_au",
        "AFTER UPDATE OF name ON publishers FOR EACH ROW",
        "b.publisher_id = new.id");
    ok = ok && mig_append_reindex_trigger(&b, "books_fts_tags_au",
        "AFTER UPDATE OF name ON tags FOR EACH ROW",
        "b.id IN (SELECT book_id FROM book_tags WHERE tag_id = new.id)");
    ok = ok && mig_append_reindex_trigger(&b, "books_fts_categories_au",
        "AFTER UPDATE OF name, rel_path ON categories FOR EACH ROW",
        "b.category_id = new.id");
    ok = ok && mig_append_reindex_trigger(&b, "books_fts_collections_au",
        "AFTER UPDATE OF name ON collections FOR EACH ROW",
        "b.id IN (SELECT book_id FROM collection_books WHERE collection_id = new.id)");
    if (!ok) {
        free(b.data);
        return NULL;
    }
    return b.data;
}

typedef struct mkt_migration {
    int version;
    const char *sql;
    char *(*build_sql)(void); /* when set, replaces sql for this migration */
} mkt_migration;

static const mkt_migration g_migrations[] = {
    {1, g_migration_1, NULL},
    {2, g_migration_2, NULL},
    {3, g_migration_3, NULL},
    {4, NULL, build_migration_4},
    {5, g_migration_5, NULL}
};

static int migration_count(void) {
    return (int)(sizeof g_migrations / sizeof g_migrations[0]);
}

int mkt_migrate_latest_version(void) {
    return g_migrations[migration_count() - 1].version;
}

int mkt_migrate_current_version(mkt_db *db) {
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db,
            "SELECT COALESCE(MAX(version), 0) FROM schema_migrations;", &stmt) != MKT_OK) {
        return -1;
    }
    int version = -1;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        version = sqlite3_column_int(stmt, 0);
    }
    sqlite3_finalize(stmt);
    return version;
}

mkt_error mkt_db_backup(mkt_db *db, const char *backup_path) {
    if (!db || !db->handle || !backup_path || backup_path[0] == '\0') return MKT_ERR_PATH;
    char *sql = sqlite3_mprintf("VACUUM INTO %Q;", backup_path);
    if (!sql) return MKT_ERR_MEMORY;
    mkt_error err = mkt_db_exec(db, sql);
    sqlite3_free(sql);
    return err;
}

static mkt_error backup_before_upgrade(mkt_db *db, const char *backup_dir, int from_version) {
    if (!backup_dir || backup_dir[0] == '\0') return MKT_ERR_PATH;
    if (!mkt_dir_create(backup_dir)) return MKT_ERR_IO;

    time_t now = time(NULL);
    struct tm *tm_now = localtime(&now);
    char stamp[32] = "unknown-date";
    if (tm_now) {
        strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", tm_now);
    }
    char name[96];
    snprintf(name, sizeof name, "maktabati-v%d-%s.db", from_version, stamp);
    char path[1200];
    if (!mkt_path_join(backup_dir, name, path, sizeof path)) return MKT_ERR_PATH;
    return mkt_db_backup(db, path);
}

mkt_error mkt_migrate(mkt_db *db, const char *backup_dir) {
    if (!db || !db->handle) return MKT_ERR_IO;

    if (mkt_db_exec(db,
            "CREATE TABLE IF NOT EXISTS schema_migrations ("
            "  version INTEGER PRIMARY KEY,"
            "  applied_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now'))"
            ");") != MKT_OK) {
        return MKT_ERR_IO;
    }

    int current = mkt_migrate_current_version(db);
    if (current < 0) return MKT_ERR_IO;

    for (int i = 0; i < migration_count(); i++) {
        const mkt_migration *m = &g_migrations[i];
        if (m->version <= current) continue;

        /* Backup an existing database before its first upgrade. */
        if (current > 0) {
            mkt_error backup_err = backup_before_upgrade(db, backup_dir, current);
            if (backup_err != MKT_OK) return backup_err;
        }

        char *built = m->build_sql ? m->build_sql() : NULL;
        const char *sql = m->build_sql ? built : m->sql;
        if (!sql) return MKT_ERR_MEMORY;

        if (mkt_db_begin(db) != MKT_OK) {
            free(built);
            return MKT_ERR_IO;
        }
        if (mkt_db_exec(db, sql) != MKT_OK) {
            mkt_db_rollback(db);
            free(built);
            return MKT_ERR_IO;
        }
        free(built);

        sqlite3_stmt *stmt = NULL;
        bool ok = false;
        if (mkt_db_prepare(db, "INSERT INTO schema_migrations(version) VALUES (?1);", &stmt) == MKT_OK) {
            sqlite3_bind_int(stmt, 1, m->version);
            ok = sqlite3_step(stmt) == SQLITE_DONE;
            sqlite3_finalize(stmt);
        }
        char pragma[64];
        snprintf(pragma, sizeof pragma, "PRAGMA user_version = %d;", m->version);
        if (!ok || mkt_db_exec(db, pragma) != MKT_OK) {
            mkt_db_rollback(db);
            return MKT_ERR_IO;
        }
        if (mkt_db_commit(db) != MKT_OK) {
            mkt_db_rollback(db);
            return MKT_ERR_IO;
        }
        current = m->version;
    }
    return MKT_OK;
}
