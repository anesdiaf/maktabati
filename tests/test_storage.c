#include "platform/data_dir.h"
#include "storage/db.h"
#include "storage/migrate.h"
#include "storage/repo_books.h"
#include "storage/repo_settings.h"
#include "storage/repo_tags.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures = 0;

static void check(int cond, const char *what) {
    if (!cond) {
        printf("FAIL: %s\n", what);
        g_failures++;
    }
}

static void remove_db_files(const char *path) {
    char side[512];
    remove(path);
    snprintf(side, sizeof side, "%s-wal", path);
    remove(side);
    snprintf(side, sizeof side, "%s-shm", path);
    remove(side);
}

static int query_int(mkt_db *db, const char *sql, int *out) {
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, sql, &stmt) != MKT_OK) return 0;
    int ok = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        *out = sqlite3_column_int(stmt, 0);
        ok = 1;
    }
    sqlite3_finalize(stmt);
    return ok;
}

static int exec_sql(mkt_db *db, const char *sql) {
    mkt_error err = mkt_db_exec(db, sql);
    if (err != MKT_OK) printf("    sqlite error: %s\n", mkt_db_errmsg(db));
    return err == MKT_OK;
}

int main(void) {
    const char *dir = "test_storage_tmp";
    const char *db_path = "test_storage_tmp/test.db";
    const char *backup_path = "test_storage_tmp/backup.db";
    char wal[512], shm[512];
    snprintf(wal, sizeof wal, "%s-wal", db_path);
    snprintf(shm, sizeof shm, "%s-shm", db_path);

    if (!mkt_dir_create(dir)) {
        printf("FAIL: cannot create temp folder %s\n", dir);
        return 1;
    }
    remove_db_files(db_path);
    remove_db_files(backup_path);

    mkt_db db;
    check(mkt_db_open(&db, db_path) == MKT_OK, "open new database");
    if (!db.handle) return 1;

    /* Latest version is reported before migration. */
    int latest = mkt_migrate_latest_version();
    check(latest == 5, "latest schema version is 5");

    /* Migration on a clean database. */
    check(mkt_migrate(&db, dir) == MKT_OK, "first migration succeeds");
    check(mkt_migrate_current_version(&db) == latest, "schema_migrations records the latest version");
    int user_version = 0;
    check(query_int(&db, "PRAGMA user_version;", &user_version) && user_version == latest,
          "PRAGMA user_version mirrors schema version");

    /* Expected tables exist. */
    const char *tables[] = {
        "settings", "categories", "books", "authors", "book_authors",
        "publishers", "tags", "book_tags", "collections", "collection_books",
        "reading_lists", "reading_list_books", "reading_progress", "notes",
        "scan_errors", "books_fts", "schema_migrations"
    };
    for (size_t i = 0; i < sizeof tables / sizeof tables[0]; i++) {
        char sql[256];
        int found = 0;
        snprintf(sql, sizeof sql,
                 "SELECT COUNT(*) FROM sqlite_master WHERE name = '%s';", tables[i]);
        check(query_int(&db, sql, &found) && found == 1, tables[i]);
    }

    /* Re-running migration is safe and keeps data. */
    check(mkt_settings_set(&db, "library_root", "C:/Books") == MKT_OK, "settings set");
    check(mkt_migrate(&db, dir) == MKT_OK, "second migration succeeds");
    check(mkt_migrate_current_version(&db) == latest, "version unchanged after re-run");
    char value[128];
    bool found = false;
    check(mkt_settings_get(&db, "library_root", value, sizeof value, &found) == MKT_OK &&
          found && strcmp(value, "C:/Books") == 0, "setting survives repeated migration");

    /* Setting update and remove. */
    check(mkt_settings_set(&db, "library_root", "D:/Books") == MKT_OK, "settings update");
    check(mkt_settings_get(&db, "library_root", value, sizeof value, &found) == MKT_OK &&
          found && strcmp(value, "D:/Books") == 0, "updated setting read back");
    check(mkt_settings_remove(&db, "library_root") == MKT_OK, "settings remove");
    check(mkt_settings_get(&db, "library_root", value, sizeof value, &found) == MKT_OK &&
          !found, "removed setting not found");
    check(mkt_settings_get(&db, "missing_key", value, sizeof value, &found) == MKT_OK &&
          !found, "missing setting returns not found");

    /* Foreign-key enforcement. */
    int fk = 0;
    check(query_int(&db, "PRAGMA foreign_keys;", &fk) && fk == 1, "foreign_keys is ON");
    check(!exec_sql(&db,
        "INSERT INTO books(filename, rel_path, rel_path_key, format, category_id) "
        "VALUES ('a.pdf', 'a.pdf', 'a.pdf', 'pdf', 999);"),
        "book with unknown category is rejected");
    check(exec_sql(&db,
        "INSERT INTO categories(name, rel_path, rel_path_key) VALUES ('Fiction', 'Fiction', 'fiction');"),
        "category insert works");
    check(exec_sql(&db,
        "INSERT INTO books(filename, rel_path, rel_path_key, format, category_id, title) "
        "VALUES ('a.pdf', 'Fiction/a.pdf', 'fiction/a.pdf', 'pdf', 1, 'Alpha');"),
        "book insert with valid category works");
    int hidden_default = -1;
    check(query_int(&db, "SELECT hidden FROM books WHERE rel_path = 'Fiction/a.pdf';",
                    &hidden_default) && hidden_default == 0,
          "books have a hidden flag that defaults to 0");

    /* Full details: metadata, authors in order, cover, and unknown ids. */
    const char *author_names[2] = { "Ann Author", "Bob Writer" };
    mkt_book_metadata_values meta;
    memset(&meta, 0, sizeof meta);
    meta.title = "Alpha";
    meta.publisher = "Test Press";
    meta.pub_year = 1999;
    meta.language = "en";
    meta.identifiers = "ISBN 123";
    meta.description = "A test book.";
    meta.authors = author_names;
    meta.author_count = 2;
    check(mkt_repo_books_set_metadata(&db, 1, &meta) == MKT_OK, "set book metadata");
    check(exec_sql(&db, "UPDATE books SET country = 'Egypt' WHERE id = 1;"),
          "set book country");
    check(mkt_repo_books_set_cover(&db, 1, "covers/book-1.jpg", "custom") == MKT_OK,
          "set book cover");
    mkt_book_details details;
    check(mkt_repo_books_get_details(&db, 1, &details) == MKT_OK, "load book details");
    check(strcmp(details.title, "Alpha") == 0, "details title");
    check(strcmp(details.title_source, "document") == 0, "details title source");
    check(strcmp(details.publisher, "Test Press") == 0, "details publisher");
    check(details.pub_year == 1999, "details year");
    check(strcmp(details.country, "Egypt") == 0, "details country");
    check(strcmp(details.language, "en") == 0, "details language");
    check(strcmp(details.identifiers, "ISBN 123") == 0, "details identifiers");
    check(strcmp(details.description, "A test book.") == 0, "details description");
    check(strcmp(details.cover_kind, "custom") == 0, "details cover kind");
    check(strcmp(details.format, "pdf") == 0, "details format");
    check(details.author_count == 2 && strcmp(details.authors[0], "Ann Author") == 0 &&
          strcmp(details.authors[1], "Bob Writer") == 0, "details authors in order");
    mkt_book_details_free(&details);
    check(details.authors == NULL && details.author_count == 0, "details free clears authors");
    check(mkt_repo_books_get_details(&db, 9999, &details) == MKT_ERR_NOT_FOUND,
          "details for unknown book not found");

    /* T11: app-only metadata editing, entity reuse, and rescan protection. */
    int user_fields = -1;
    check(query_int(&db, "SELECT user_fields FROM books WHERE id = 1;", &user_fields) &&
          user_fields == 0, "user_fields defaults to 0");
    mkt_book_metadata_edit edit;
    memset(&edit, 0, sizeof edit);
    edit.title = "  Alpha Edited  ";
    edit.authors = " Ann Author, , Cara Critic,Bob Writer ";
    edit.publisher = "  Edited Press  ";
    edit.pub_year = 2020;
    edit.country = " Morocco ";
    edit.language = " fr ";
    edit.identifiers = " ISBN 999 ";
    edit.description = " Edited in the app. ";
    check(mkt_repo_books_update_app_metadata(&db, 1, &edit) == MKT_OK,
          "save app metadata");
    check(mkt_repo_books_get_details(&db, 1, &details) == MKT_OK,
          "reload edited details");
    check(strcmp(details.title, "Alpha Edited") == 0, "edited title is trimmed");
    check(strcmp(details.title_source, "user") == 0, "edited title source is user");
    check(strcmp(details.publisher, "Edited Press") == 0, "edited publisher");
    check(details.pub_year == 2020, "edited year");
    check(strcmp(details.country, "Morocco") == 0, "edited country");
    check(strcmp(details.language, "fr") == 0, "edited language");
    check(strcmp(details.identifiers, "ISBN 999") == 0, "edited identifiers");
    check(strcmp(details.description, "Edited in the app.") == 0,
          "edited description");
    check(details.author_count == 3 && strcmp(details.authors[0], "Ann Author") == 0 &&
          strcmp(details.authors[1], "Cara Critic") == 0 &&
          strcmp(details.authors[2], "Bob Writer") == 0,
          "edited authors are trimmed, ordered, and skip empty entries");
    check(details.user_fields == (MKT_BOOK_FIELD_TITLE | MKT_BOOK_FIELD_AUTHORS |
                                  MKT_BOOK_FIELD_PUBLISHER | MKT_BOOK_FIELD_YEAR |
                                  MKT_BOOK_FIELD_COUNTRY | MKT_BOOK_FIELD_LANGUAGE |
                                  MKT_BOOK_FIELD_IDENTIFIERS |
                                  MKT_BOOK_FIELD_DESCRIPTION),
          "every saved field is marked as edited in the app");
    mkt_book_details_free(&details);

    int count = 0;
    check(query_int(&db, "SELECT COUNT(*) FROM authors WHERE name_key = 'ann author';",
                    &count) && count == 1,
          "existing author entity is reused");
    check(query_int(&db, "SELECT COUNT(*) FROM authors WHERE name_key = 'cara critic';",
                    &count) && count == 1,
          "new author entity is created once");
    check(query_int(&db, "SELECT COUNT(*) FROM publishers WHERE name_key = 'edited press';",
                    &count) && count == 1,
          "new publisher entity is created");

    /* A second book reuses the same author and publisher entities. */
    check(exec_sql(&db,
        "INSERT INTO books(filename, rel_path, rel_path_key, format, category_id) "
        "VALUES ('b.epub', 'Fiction/b.epub', 'fiction/b.epub', 'epub', 1);"),
        "insert second book");
    memset(&edit, 0, sizeof edit);
    edit.authors = "cara critic, ANN AUTHOR";
    edit.publisher = "EDITED PRESS";
    check(mkt_repo_books_update_app_metadata(&db, 2, &edit) == MKT_OK,
          "save metadata for second book");
    check(mkt_repo_books_get_details(&db, 2, &details) == MKT_OK &&
          details.author_count == 2 &&
          strcmp(details.authors[0], "Cara Critic") == 0 &&
          strcmp(details.authors[1], "Ann Author") == 0 &&
          strcmp(details.publisher, "Edited Press") == 0,
          "second book reuses canonical author and publisher names");
    check(details.user_fields == (MKT_BOOK_FIELD_AUTHORS | MKT_BOOK_FIELD_PUBLISHER),
          "only changed fields are marked on the second book");
    mkt_book_details_free(&details);
    check(query_int(&db, "SELECT COUNT(*) FROM authors WHERE name_key = 'cara critic';",
                    &count) && count == 1,
          "author entity is shared across books");
    check(query_int(&db, "SELECT COUNT(*) FROM book_authors ba JOIN authors a "
                         "ON a.id = ba.author_id WHERE a.name_key = 'cara critic';",
                    &count) && count == 2,
          "author association exists for both books");
    check(query_int(&db, "SELECT COUNT(*) FROM publishers WHERE name_key = 'edited press';",
                    &count) && count == 1,
          "publisher entity is shared across books");

    /* Extraction is rerun but never overwrites fields edited in the app. */
    const char *doc_authors[1] = { "Document Author" };
    memset(&meta, 0, sizeof meta);
    meta.title = "Document Title";
    meta.publisher = "Document Press";
    meta.pub_year = 1975;
    meta.language = "de";
    meta.identifiers = "DOC-ID";
    meta.description = "Document description";
    meta.authors = doc_authors;
    meta.author_count = 1;
    meta.raw_metadata = "{}";
    check(mkt_repo_books_set_metadata(&db, 1, &meta) == MKT_OK,
          "rerun extraction for an edited book");
    check(mkt_repo_books_get_details(&db, 1, &details) == MKT_OK &&
          strcmp(details.title, "Alpha Edited") == 0 &&
          details.author_count == 3 &&
          strcmp(details.authors[1], "Cara Critic") == 0 &&
          strcmp(details.publisher, "Edited Press") == 0 &&
          details.pub_year == 2020 && strcmp(details.language, "fr") == 0 &&
          strcmp(details.identifiers, "ISBN 999") == 0 &&
          strcmp(details.description, "Edited in the app.") == 0,
          "extraction preserves every field edited in the app");
    mkt_book_details_free(&details);

    /* Clearing a field in the app is preserved too. */
    memset(&edit, 0, sizeof edit);
    edit.title = "Alpha Edited";
    edit.authors = "Ann Author, Cara Critic, Bob Writer";
    edit.publisher = "Edited Press";
    edit.country = "Morocco";
    edit.language = "fr";
    edit.identifiers = "ISBN 999";
    edit.description = "";
    check(mkt_repo_books_update_app_metadata(&db, 1, &edit) == MKT_OK,
          "clear year and description in the app");
    check(mkt_repo_books_set_metadata(&db, 1, &meta) == MKT_OK,
          "rerun extraction after clearing fields");
    check(mkt_repo_books_get_details(&db, 1, &details) == MKT_OK &&
          details.pub_year == 0 && details.description[0] == '\0' &&
          strcmp(details.title, "Alpha Edited") == 0,
          "cleared fields stay empty after extraction");
    mkt_book_details_free(&details);

    /* Fields never edited in the app still follow the document metadata. */
    check(exec_sql(&db,
        "INSERT INTO books(filename, rel_path, rel_path_key, format, category_id) "
        "VALUES ('c.pdf', 'Fiction/c.pdf', 'fiction/c.pdf', 'pdf', 1);"),
        "insert third book");
    memset(&edit, 0, sizeof edit);
    edit.country = "Tunisia";
    check(mkt_repo_books_update_app_metadata(&db, 3, &edit) == MKT_OK,
          "save country for third book");
    check(mkt_repo_books_get_details(&db, 3, &details) == MKT_OK &&
          details.user_fields == MKT_BOOK_FIELD_COUNTRY &&
          strcmp(details.country, "Tunisia") == 0,
          "only the country is marked on the third book");
    mkt_book_details_free(&details);
    check(mkt_repo_books_set_metadata(&db, 3, &meta) == MKT_OK,
          "extraction fills fields not edited in the app");
    check(mkt_repo_books_get_details(&db, 3, &details) == MKT_OK &&
          strcmp(details.title, "Document Title") == 0 &&
          strcmp(details.title_source, "document") == 0 &&
          details.author_count == 1 &&
          strcmp(details.authors[0], "Document Author") == 0 &&
          strcmp(details.publisher, "Document Press") == 0 &&
          details.pub_year == 1975 && strcmp(details.country, "Tunisia") == 0 &&
          strcmp(details.language, "de") == 0 &&
          strcmp(details.identifiers, "DOC-ID") == 0 &&
          strcmp(details.description, "Document description") == 0 &&
          details.user_fields == MKT_BOOK_FIELD_COUNTRY,
          "extraction updates unedited fields and keeps the edited country");
    mkt_book_details_free(&details);

    /* Invalid edits leave the book unchanged. */
    memset(&edit, 0, sizeof edit);
    edit.title = "Should Not Save";
    edit.pub_year = 10000;
    check(mkt_repo_books_update_app_metadata(&db, 3, &edit) == MKT_ERR_IO,
          "out-of-range year is rejected");
    check(mkt_repo_books_get_details(&db, 3, &details) == MKT_OK &&
          strcmp(details.title, "Document Title") == 0 && details.pub_year == 1975,
          "rejected edit leaves metadata unchanged");
    mkt_book_details_free(&details);
    edit.pub_year = 0;
    check(mkt_repo_books_update_app_metadata(&db, 9999, &edit) == MKT_ERR_NOT_FOUND,
          "editing an unknown book reports not found");

    check(!exec_sql(&db,
        "INSERT INTO books(filename, rel_path, rel_path_key, format) "
        "VALUES ('b.txt', 'b.txt', 'b.txt', 'txt');"),
        "unsupported format is rejected");
    check(!exec_sql(&db,
        "INSERT INTO reading_progress(book_id, status) VALUES (1, 'bogus');"),
        "invalid reading status is rejected");

    /* Transaction rollback and commit helpers. */
    check(mkt_db_begin(&db) == MKT_OK, "begin");
    check(mkt_settings_set(&db, "tx_key", "rollback_me") == MKT_OK, "set inside transaction");
    mkt_db_rollback(&db);
    check(mkt_settings_get(&db, "tx_key", value, sizeof value, &found) == MKT_OK && !found,
          "rollback undoes the setting");
    check(mkt_db_begin(&db) == MKT_OK, "begin again");
    check(mkt_settings_set(&db, "tx_key", "keep_me") == MKT_OK, "set inside transaction");
    check(mkt_db_commit(&db) == MKT_OK, "commit");
    check(mkt_settings_get(&db, "tx_key", value, sizeof value, &found) == MKT_OK &&
          found && strcmp(value, "keep_me") == 0, "commit keeps the setting");

    /* Backup via VACUUM INTO contains committed data. */
    check(mkt_db_backup(&db, backup_path) == MKT_OK, "backup succeeds");
    check(mkt_db_backup(&db, backup_path) == MKT_ERR_IO, "backup refuses to overwrite");

    /* FTS5 index is maintained by triggers: existing books are indexed and
     * edited titles and deleted books update the index. */
    int fts_rows = 0;
    check(query_int(&db, "SELECT COUNT(*) FROM books_fts;", &fts_rows) && fts_rows == 3,
          "fts index holds every book row");
    int matched = 0;
    check(query_int(&db,
        "SELECT rowid FROM books_fts WHERE books_fts MATCH 'Edited*' LIMIT 1;", &matched) &&
        matched == 1, "fts5 prefix match finds the edited title");
    check(query_int(&db,
        "SELECT rowid FROM books_fts WHERE books_fts MATCH 'Document*' LIMIT 1;", &matched) &&
        matched == 3, "fts5 prefix match finds the document title");
    check(mkt_repo_books_delete(&db, 3) == MKT_OK, "delete third book");
    check(query_int(&db,
        "SELECT COUNT(*) FROM books_fts WHERE books_fts MATCH 'Document*';", &matched) &&
        matched == 0, "deleting a book removes it from the fts index");
    check(query_int(&db, "SELECT COUNT(*) FROM books_fts;", &fts_rows) && fts_rows == 2,
          "fts index drops the deleted row");

    /* Tag CRUD and book assignment. */
    long long tag_id = 0;
    check(mkt_repo_tags_get_or_create(&db, "Work", &tag_id) == MKT_OK && tag_id > 0,
          "create tag");
    long long tag_id2 = 0;
    check(mkt_repo_tags_get_or_create(&db, "work", &tag_id2) == MKT_OK &&
          tag_id2 == tag_id, "duplicate tag name reuses id");
    mkt_tag found_tag;
    memset(&found_tag, 0, sizeof found_tag);
    check(mkt_repo_tags_find_by_name(&db, "WORK", &found_tag) == MKT_OK &&
          found_tag.id == tag_id, "find tag by name case-insensitive");
    mkt_tag_list tag_list;
    memset(&tag_list, 0, sizeof tag_list);
    check(mkt_repo_tags_list(&db, &tag_list) == MKT_OK && tag_list.count == 1,
          "list tags");
    mkt_tag_list_free(&tag_list);
    check(mkt_repo_tags_rename(&db, tag_id, "Work2") == MKT_OK, "rename tag");
    check(mkt_repo_tags_find_by_name(&db, "Work2", &found_tag) == MKT_OK,
          "renamed tag found");
    /* assign to book 1 */
    check(mkt_repo_tags_assign(&db, 1, tag_id) == MKT_OK, "assign tag to book");
    check(mkt_repo_tags_assign(&db, 1, tag_id) == MKT_OK, "duplicate assign ignored");
    mkt_tag_list book_tags;
    memset(&book_tags, 0, sizeof book_tags);
    check(mkt_repo_tags_for_book(&db, 1, &book_tags) == MKT_OK && book_tags.count == 1,
          "book has tag");
    mkt_tag_list_free(&book_tags);
    long long *ids = NULL;
    size_t id_count = 0;
    check(mkt_repo_tags_book_ids(&db, tag_id, &ids, &id_count) == MKT_OK &&
          id_count == 1 && ids[0] == 1, "tag has book");
    free(ids);
    check(mkt_repo_tags_unassign(&db, 1, tag_id) == MKT_OK, "unassign tag");
    memset(&book_tags, 0, sizeof book_tags);
    check(mkt_repo_tags_for_book(&db, 1, &book_tags) == MKT_OK && book_tags.count == 0,
          "book tag removed");
    mkt_tag_list_free(&book_tags);
    check(mkt_repo_tags_clear_book(&db, 1) == MKT_OK, "clear book tags");
    check(mkt_repo_tags_delete(&db, tag_id) == MKT_OK, "delete tag");
    memset(&tag_list, 0, sizeof tag_list);
    check(mkt_repo_tags_list(&db, &tag_list) == MKT_OK && tag_list.count == 0,
          "no tags after delete");
    mkt_tag_list_free(&tag_list);

    mkt_db_close(&db);

    /* The backup file is a valid database with the committed setting. */
    mkt_db backup_db;
    check(mkt_db_open(&backup_db, backup_path) == MKT_OK, "open backup");
    check(mkt_settings_get(&backup_db, "tx_key", value, sizeof value, &found) == MKT_OK &&
          found && strcmp(value, "keep_me") == 0, "backup has committed setting");
    check(mkt_repo_books_get_details(&backup_db, 1, &details) == MKT_OK &&
          strcmp(details.title, "Alpha Edited") == 0 &&
          strcmp(details.publisher, "Edited Press") == 0 &&
          details.author_count == 3,
          "backup keeps app-edited metadata");
    mkt_book_details_free(&details);
    mkt_db_close(&backup_db);

    remove_db_files(db_path);
    remove_db_files(backup_path);
    remove(wal);
    remove(shm);
    if (g_failures == 0) printf("test_storage: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
