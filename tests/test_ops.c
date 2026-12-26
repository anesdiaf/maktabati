#include "library/book_ops.h"
#include "library/category_fs.h"
#include "library/library_root.h"
#include "library/scanner.h"
#include "platform/data_dir.h"
#include "storage/db.h"
#include "storage/migrate.h"
#include "storage/repo_books.h"
#include "storage/repo_categories.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static int g_failures = 0;

static void check(int cond, const char *what) {
    if (!cond) {
        printf("FAIL: %s\n", what);
        g_failures++;
    }
}

#ifdef _WIN32
static void utf8_to_wide(const char *utf8, wchar_t *out, int cap) {
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, cap);
}

static bool remove_tree_w(const wchar_t *path) {
    wchar_t pattern[1400];
    swprintf(pattern, sizeof pattern / sizeof pattern[0], L"%ls\\*", path);
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(pattern, &data);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;
            wchar_t child[1400];
            swprintf(child, sizeof child / sizeof child[0], L"%ls\\%ls", path, data.cFileName);
            if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) remove_tree_w(child);
            else DeleteFileW(child);
        } while (FindNextFileW(find, &data));
        FindClose(find);
    }
    return RemoveDirectoryW(path) != 0;
}

static bool write_file_utf8(const char *path, const char *text) {
    wchar_t wide[1400];
    utf8_to_wide(path, wide, 1400);
    FILE *f = _wfopen(wide, L"wb");
    if (!f) return false;
    fputs(text, f);
    fclose(f);
    return true;
}

static bool read_file_utf8(const char *path, char *out, size_t cap) {
    wchar_t wide[1400];
    utf8_to_wide(path, wide, 1400);
    FILE *f = _wfopen(wide, L"rb");
    if (!f) return false;
    size_t n = fread(out, 1, cap - 1, f);
    out[n] = '\0';
    fclose(f);
    return true;
}

static bool file_exists_utf8(const char *path) {
    wchar_t wide[1400];
    utf8_to_wide(path, wide, 1400);
    DWORD attrs = GetFileAttributesW(wide);
    return attrs != INVALID_FILE_ATTRIBUTES;
}

static bool make_dirs(const char *path) {
    wchar_t wide[1400];
    utf8_to_wide(path, wide, 1400);
    for (wchar_t *p = wide; *p; p++) {
        if (*p == L'/' || *p == L'\\') {
            wchar_t saved = *p;
            *p = L'\0';
            if (wide[0]) CreateDirectoryW(wide, NULL);
            *p = saved;
        }
    }
    return CreateDirectoryW(wide, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
}
#endif

static const mkt_book_list_item *find_list_book(const mkt_book_list *list, long long id) {
    for (size_t i = 0; i < list->count; i++) {
        if (list->items[i].id == id) return &list->items[i];
    }
    return NULL;
}

static mkt_error set_title(mkt_db *db, long long id, const char *title) {
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "UPDATE books SET title = ?2 WHERE id = ?1;", &stmt) != MKT_OK) {
        return MKT_ERR_IO;
    }
    sqlite3_bind_int64(stmt, 1, id);
    sqlite3_bind_text(stmt, 2, title, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MKT_OK : MKT_ERR_IO;
}

static void get_title(mkt_db *db, long long id, char *out, size_t cap) {
    out[0] = '\0';
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, "SELECT COALESCE(title, '') FROM books WHERE id = ?1;", &stmt) == MKT_OK) {
        sqlite3_bind_int64(stmt, 1, id);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            const unsigned char *t = sqlite3_column_text(stmt, 0);
            if (t) snprintf(out, cap, "%s", (const char *)t);
        }
        sqlite3_finalize(stmt);
    }
}

static int count_all_rows(mkt_db *db) {
    sqlite3_stmt *stmt = NULL;
    int count = -1;
    if (mkt_db_prepare(db, "SELECT COUNT(*) FROM books;", &stmt) == MKT_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) count = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);
    }
    return count;
}

static long long category_id_by_rel(mkt_db *db, const char *rel) {
    mkt_category_list cats;
    long long id = 0;
    if (mkt_repo_categories_list(db, &cats) == MKT_OK) {
        for (size_t i = 0; i < cats.count; i++) {
            if (strcmp(cats.items[i].rel_path, rel) == 0) id = cats.items[i].id;
        }
        mkt_category_list_free(&cats);
    }
    return id;
}

int main(void) {
    const char *base = "test_ops_tmp";
    const char *root = "test_ops_tmp/root";
    const char *db_path = "test_ops_tmp/ops.db";
#ifdef _WIN32
    _putenv_s("MAKTABATI_DATA_DIR", "test_ops_tmp/data");
#else
    setenv("MAKTABATI_DATA_DIR", "test_ops_tmp/data", 1);
#endif
    char side[512];

#ifdef _WIN32
    wchar_t base_w[512];
    utf8_to_wide(base, base_w, 512);
    remove_tree_w(base_w);
#endif
    remove(db_path);
    snprintf(side, sizeof side, "%s-wal", db_path);
    remove(side);
    snprintf(side, sizeof side, "%s-shm", db_path);
    remove(side);

    check(mkt_dir_create(base), "create temp base");
    check(mkt_dir_create(root), "create root");

#ifdef _WIN32
    check(make_dirs("test_ops_tmp/root/Fiction"), "create Fiction folder");
    check(make_dirs("test_ops_tmp/root/Science"), "create Science folder");
    check(write_file_utf8("test_ops_tmp/root/rootbook.pdf", "root"), "write root book");
    check(write_file_utf8("test_ops_tmp/root/Fiction/story.epub", "fiction"), "write Fiction book");
    check(write_file_utf8("test_ops_tmp/root/Fiction/shared.pdf", "old fiction"), "write Fiction shared book");
    check(write_file_utf8("test_ops_tmp/root/Science/shared.pdf", "science shared"), "write Science shared book");

    mkt_db db;
    check(mkt_db_open(&db, db_path) == MKT_OK, "open ops database");
    check(mkt_migrate(&db, "test_ops_tmp/backups") == MKT_OK, "migrate ops database");
    check(mkt_library_set_root(&db, root) == MKT_OK, "set ops root");
    mkt_scan_report rep;
    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK, "initial scan");
    check(rep.books_added == 4, "initial scan adds 4 books");

    mkt_book_list list;
    check(mkt_repo_books_list_all(&db, &list) == MKT_OK && list.count == 4, "list all books");
    long long root_id = 0, story_id = 0, fiction_shared_id = 0;
    for (size_t i = 0; i < list.count; i++) {
        if (strcmp(list.items[i].rel_path, "rootbook.pdf") == 0) root_id = list.items[i].id;
        if (strcmp(list.items[i].rel_path, "Fiction/story.epub") == 0) story_id = list.items[i].id;
        if (strcmp(list.items[i].rel_path, "Fiction/shared.pdf") == 0) {
            fiction_shared_id = list.items[i].id;
        }
    }
    check(root_id > 0 && story_id > 0 && fiction_shared_id > 0, "find books in list");
    mkt_book_list_free(&list);

    /* Move with metadata link: row id and title stay with the moved file. */
    check(set_title(&db, root_id, "My Root Book") == MKT_OK, "set book title");
    mkt_import_result res;
    memset(&res, 0, sizeof res);
    check(mkt_book_relocate(root, "rootbook.pdf", "Science", MKT_IMPORT_MOVE,
                            MKT_IMPORT_KEEP_BOTH, &res) == MKT_OK, "move root book to Science");
    check(!file_exists_utf8("test_ops_tmp/root/rootbook.pdf"), "move removes the root source");
    check(file_exists_utf8("test_ops_tmp/root/Science/rootbook.pdf"), "move places file in Science");
    check(strcmp(res.dest_rel_path, "Science/rootbook.pdf") == 0, "move result path");
    long long science_id = category_id_by_rel(&db, "Science");
    check(science_id > 0, "Science category exists");
    char key[1024];
    check(mkt_path_key(res.dest_rel_path, key, sizeof key), "new path key");
    check(mkt_repo_books_move_path(&db, root_id, science_id, res.dest_filename,
                                   res.dest_rel_path, key) == MKT_OK, "update book path in database");
    mkt_book_list moved_list;
    check(mkt_repo_books_list_all(&db, &moved_list) == MKT_OK && moved_list.count == 4,
          "list after move keeps 4 books");
    const mkt_book_list_item *moved = find_list_book(&moved_list, root_id);
    check(moved != NULL, "moved book keeps the same row id");
    check(moved && strcmp(moved->rel_path, "Science/rootbook.pdf") == 0, "moved book has the new path");
    check(moved && moved->category_id == science_id, "moved book has Science category");
    char title[128];
    get_title(&db, root_id, title, sizeof title);
    check(strcmp(title, "My Root Book") == 0, "metadata stays linked after move");
    check(count_all_rows(&db) == 4, "move does not create a second record");
    mkt_book_list_free(&moved_list);

    /* Name clash with keep both gives "shared (2).pdf" and leaves the old file. */
    memset(&res, 0, sizeof res);
    check(mkt_book_relocate(root, "Fiction/shared.pdf", "Science", MKT_IMPORT_COPY,
                            MKT_IMPORT_KEEP_BOTH, &res) == MKT_OK, "copy with name clash");
    check(res.renamed && strcmp(res.dest_filename, "shared (2).pdf") == 0,
          "copy clash gets shared (2).pdf");
    char content[64] = "";
    check(read_file_utf8("test_ops_tmp/root/Science/shared.pdf", content, sizeof content) &&
          strcmp(content, "science shared") == 0, "existing destination untouched on copy");
    check(read_file_utf8("test_ops_tmp/root/Science/shared (2).pdf", content, sizeof content) &&
          strcmp(content, "old fiction") == 0, "copied file has the source content");
    check(file_exists_utf8("test_ops_tmp/root/Fiction/shared.pdf"), "copy keeps the source file");

    /* Copy creates a separate record; the original stays intact. */
    check(mkt_path_key(res.dest_rel_path, key, sizeof key), "copy path key");
    mkt_book_new nb;
    memset(&nb, 0, sizeof nb);
    long long fsize = 0, fmtime = 0;
    check(mkt_book_file_info(root, res.dest_rel_path, &fsize, &fmtime) == MKT_OK, "file info");
    check(fsize == 11, "file info size matches");
    check(mkt_book_file_info(root, "Science/missing.pdf", &fsize, &fmtime) == MKT_ERR_NOT_FOUND,
          "file info reports a missing file");
    nb.category_id = science_id;
    nb.filename = res.dest_filename;
    nb.rel_path = res.dest_rel_path;
    nb.rel_path_key = key;
    nb.format = mkt_book_format_from_name(res.dest_filename);
    nb.file_size = fsize;
    nb.mtime_ns = fmtime;
    long long copy_id = 0;
    check(nb.format && strcmp(nb.format, "pdf") == 0, "copy format from name");
    check(mkt_repo_books_insert_scan(&db, &nb, &copy_id) == MKT_OK && copy_id != 0,
          "copy record inserted");
    mkt_book_list copy_list;
    check(mkt_repo_books_list_all(&db, &copy_list) == MKT_OK && copy_list.count == 5,
          "copy adds a separate record");
    const mkt_book_list_item *original = NULL;
    for (size_t i = 0; i < copy_list.count; i++) {
        if (strcmp(copy_list.items[i].rel_path, "Fiction/shared.pdf") == 0) original = &copy_list.items[i];
    }
    check(original != NULL && original->id != copy_id, "original record stays intact after copy");
    mkt_book_list_free(&copy_list);

    /* Overwrite move replaces the destination and removes the source. */
    memset(&res, 0, sizeof res);
    check(mkt_book_relocate(root, "Fiction/shared.pdf", "Science", MKT_IMPORT_MOVE,
                            MKT_IMPORT_OVERWRITE, &res) == MKT_OK, "overwrite move");
    check(strcmp(res.dest_rel_path, "Science/shared.pdf") == 0, "overwrite keeps the name");
    check(!file_exists_utf8("test_ops_tmp/root/Fiction/shared.pdf"), "overwrite move removes source");
    check(read_file_utf8("test_ops_tmp/root/Science/shared.pdf", content, sizeof content) &&
          strcmp(content, "old fiction") == 0, "overwrite replaces destination content");
    check(file_exists_utf8("test_ops_tmp/root/Science/shared (2).pdf"), "numbered copy still exists");
    check(mkt_path_key(res.dest_rel_path, key, sizeof key), "overwrite path key");
    check(mkt_repo_books_delete_other_by_key(&db, key, fiction_shared_id) == MKT_OK,
          "overwrite removes the replaced book record");
    check(mkt_repo_books_move_path(&db, fiction_shared_id, science_id, res.dest_filename,
                                   res.dest_rel_path, key) == MKT_OK,
          "overwrite move updates the source record");

    /* Failed move: bad destination keeps the source file. */
    check(mkt_book_relocate(root, "Fiction/story.epub", "NoSuchFolder", MKT_IMPORT_MOVE,
                            MKT_IMPORT_KEEP_BOTH, &res) == MKT_ERR_NOT_FOUND,
          "move to missing folder rejected");
    check(file_exists_utf8("test_ops_tmp/root/Fiction/story.epub"), "failed move keeps the source");
    check(mkt_book_relocate(root, "../outside.pdf", "Science", MKT_IMPORT_MOVE,
                            MKT_IMPORT_KEEP_BOTH, &res) == MKT_ERR_PATH,
          "path traversal source rejected");

    /* Delete file: safe guards, then real delete and row removal. */
    check(mkt_book_delete_file(root, "../outside.pdf") == MKT_ERR_PATH,
          "delete refuses paths outside the root");
    check(mkt_book_delete_file(root, "Fiction") == MKT_ERR_PATH,
          "delete refuses folders");
    check(mkt_book_delete_file(root, "Science/missing.pdf") == MKT_ERR_NOT_FOUND,
          "delete reports a missing file");
    check(mkt_book_delete_file(root, "Fiction/story.epub") == MKT_OK, "delete confirmed file");
    check(!file_exists_utf8("test_ops_tmp/root/Fiction/story.epub"), "deleted file is gone");
    check(mkt_repo_books_delete(&db, story_id) == MKT_OK, "delete book record");
    mkt_book_list after_delete;
    check(mkt_repo_books_list_all(&db, &after_delete) == MKT_OK && after_delete.count == 3,
          "delete removes the record");
    check(find_list_book(&after_delete, story_id) == NULL, "deleted record is not listed");
    mkt_book_list_free(&after_delete);

    /* Remove from library: hidden from the list, file stays, scan ignores it. */
    check(mkt_repo_books_hide(&db, root_id) == MKT_OK, "hide book");
    mkt_book_list hidden_list;
    check(mkt_repo_books_list_all(&db, &hidden_list) == MKT_OK && hidden_list.count == 2,
          "hidden book is not listed");
    check(find_list_book(&hidden_list, root_id) == NULL, "hidden book id is not in the list");
    mkt_book_list_free(&hidden_list);
    check(file_exists_utf8("test_ops_tmp/root/Science/rootbook.pdf"),
          "remove from library keeps the file");
    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK, "scan after hide");
    check(rep.files_found == 2, "scan ignores the hidden file");
    check(rep.books_missing == 0, "hidden file is not reported missing");
    check(count_all_rows(&db) == 3, "hidden record stays in the database");
    mkt_book_list hidden_after_scan;
    check(mkt_repo_books_list_all(&db, &hidden_after_scan) == MKT_OK &&
          hidden_after_scan.count == 2, "hidden book stays hidden after scan");
    mkt_book_list_free(&hidden_after_scan);

    /* When the hidden file is gone too, the next scan drops the stale record. */
    check(mkt_book_delete_file(root, "Science/rootbook.pdf") == MKT_OK, "delete hidden file on disk");
    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK, "scan after hidden file removed");
    check(count_all_rows(&db) == 2, "scan removes the stale hidden record");
    check(write_file_utf8("test_ops_tmp/root/Science/rootbook.pdf", "again"),
          "write file at the same path again");
    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK, "scan after file returns");
    check(rep.books_added == 1, "returning file is added again");

    mkt_db_close(&db);
#endif

#ifdef _WIN32
    remove_tree_w(base_w);
#endif
    if (g_failures == 0) printf("test_ops: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
