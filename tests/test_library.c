#include "library/category_fs.h"
#include "library/library_root.h"
#include "platform/data_dir.h"
#include "storage/db.h"
#include "storage/migrate.h"
#include "storage/repo_categories.h"

#include <stdio.h>
#include <string.h>
#include <wchar.h>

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
static bool remove_tree_w(const wchar_t *path) {
    wchar_t pattern[1200];
    swprintf(pattern, sizeof pattern / sizeof pattern[0], L"%ls\\*", path);
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(pattern, &data);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;
            wchar_t child[1200];
            swprintf(child, sizeof child / sizeof child[0], L"%ls\\%ls", path, data.cFileName);
            if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                remove_tree_w(child);
            } else {
                DeleteFileW(child);
            }
        } while (FindNextFileW(find, &data));
        FindClose(find);
    }
    return RemoveDirectoryW(path) != 0;
}

static void utf8_to_wide(const char *utf8, wchar_t *out, int cap) {
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, cap);
}

static bool write_text_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fputs(text, f);
    fclose(f);
    return true;
}
#endif

static int count_categories(mkt_db *db) {
    sqlite3_stmt *stmt = NULL;
    int count = 0;
    if (mkt_db_prepare(db, "SELECT COUNT(*) FROM categories;", &stmt) == MKT_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) count = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);
    }
    return count;
}

static bool category_rel_exists(mkt_db *db, const char *rel) {
    sqlite3_stmt *stmt = NULL;
    bool found = false;
    if (mkt_db_prepare(db, "SELECT 1 FROM categories WHERE rel_path = ?1;", &stmt) == MKT_OK) {
        sqlite3_bind_text(stmt, 1, rel, -1, SQLITE_TRANSIENT);
        found = sqlite3_step(stmt) == SQLITE_ROW;
        sqlite3_finalize(stmt);
    }
    return found;
}

static long long category_id_for(mkt_db *db, const char *rel) {
    sqlite3_stmt *stmt = NULL;
    long long id = 0;
    if (mkt_db_prepare(db, "SELECT id FROM categories WHERE rel_path = ?1;", &stmt) == MKT_OK) {
        sqlite3_bind_text(stmt, 1, rel, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) == SQLITE_ROW) id = sqlite3_column_int64(stmt, 0);
        sqlite3_finalize(stmt);
    }
    return id;
}

int main(void) {
    const char *base = "test_library_tmp";
    const char *root = "test_library_tmp/root";
    const char *db_path = "test_library_tmp/library.db";
    const char *file_path = "test_library_tmp/not_a_folder.txt";

#ifdef _WIN32
    wchar_t base_w[512], root_w[512];
    utf8_to_wide(base, base_w, 512);
    utf8_to_wide(root, root_w, 512);
    remove_tree_w(base_w);
#endif
    remove(db_path);
    char side[512];
    snprintf(side, sizeof side, "%s-wal", db_path);
    remove(side);
    snprintf(side, sizeof side, "%s-shm", db_path);
    remove(side);

    check(mkt_dir_create(base), "create temp base folder");
    check(mkt_dir_create(root), "create library root folder");

    /* Root validation. */
    check(mkt_library_validate_root(root) == MKT_OK, "valid root accepted");
    check(mkt_library_validate_root("test_library_tmp/missing_dir") == MKT_ERR_NOT_FOUND,
          "missing root rejected");
#ifdef _WIN32
    check(write_text_file(file_path, "x"), "create test file");
    check(mkt_library_validate_root(file_path) == MKT_ERR_PATH, "file is not a valid root");
#endif

    mkt_db db;
    check(mkt_db_open(&db, db_path) == MKT_OK, "open library test database");
    check(mkt_migrate(&db, "test_library_tmp/backups") == MKT_OK, "migrate database");

    /* Root persistence across close and reopen. */
    check(mkt_library_get_root(&db, side, sizeof side) == false, "no root before setting");
    check(mkt_library_set_root(&db, root) == MKT_OK, "set library root");
    char root_saved[1024] = "";
    check(mkt_library_get_root(&db, root_saved, sizeof root_saved) &&
          strcmp(root_saved, root) == 0, "root read back");
    mkt_db_close(&db);
    check(mkt_db_open(&db, db_path) == MKT_OK, "reopen database");
    check(mkt_library_get_root(&db, root_saved, sizeof root_saved) &&
          strcmp(root_saved, root) == 0, "root persists after reopen");
    check(count_categories(&db) == 0, "fresh root has no categories");

    /* Name and path validation. */
    check(mkt_category_name_valid("Fiction"), "simple name valid");
    check(mkt_category_name_valid("علوم"), "Arabic name valid");
    check(!mkt_category_name_valid(""), "empty name rejected");
    check(!mkt_category_name_valid("a/b"), "slash rejected");
    check(!mkt_category_name_valid(".."), "dotdot rejected");
    check(!mkt_category_name_valid("CON"), "reserved name rejected");
    check(!mkt_category_name_valid("bad:name"), "colon rejected");
    check(!mkt_category_name_valid("trail "), "trailing space rejected");
    check(!mkt_category_name_valid("trail."), "trailing dot rejected");
    check(mkt_category_relpath_valid("Fiction/Sci-Fi", NULL) == MKT_OK, "nested rel path valid");
    check(mkt_category_relpath_valid("/Fiction", NULL) == MKT_ERR_PATH, "leading slash rejected");
    check(mkt_category_relpath_valid("Fiction//Sub", NULL) == MKT_ERR_PATH, "empty segment rejected");
    check(mkt_category_relpath_valid("Fiction/../Sub", NULL) == MKT_ERR_PATH, "dotdot segment rejected");

    /* Create categories on disk and in the database. */
    check(mkt_library_create_category(&db, root, NULL, "Fiction") == MKT_OK, "create Fiction");
    check(mkt_category_fs_exists(root, "Fiction"), "Fiction folder exists");
    check(category_rel_exists(&db, "Fiction"), "Fiction row exists");
    check(mkt_library_create_category(&db, root, NULL, "Fiction") == MKT_ERR_EXISTS,
          "duplicate root category rejected");
    check(mkt_library_create_category(&db, root, "Fiction", "Sci-Fi") == MKT_OK,
          "create subcategory Sci-Fi");
    check(mkt_category_fs_exists(root, "Fiction/Sci-Fi"), "Sci-Fi folder exists");
    check(category_rel_exists(&db, "Fiction/Sci-Fi"), "Sci-Fi row exists");
    check(mkt_library_create_category(&db, root, NULL, "علوم") == MKT_OK,
          "create Arabic category");
    check(mkt_category_fs_exists(root, "علوم"), "Arabic folder exists");

    /* Depth limit: 20 levels allowed, 21 rejected. */
    char parent[1024] = "";
    for (int i = 1; i <= 20; i++) {
        char name[32];
        snprintf(name, sizeof name, "Level%d", i);
        char rel[1024];
        if (parent[0]) snprintf(rel, sizeof rel, "%s/%s", parent, name);
        else snprintf(rel, sizeof rel, "%s", name);
        check(mkt_library_create_category(&db, root, parent[0] ? parent : NULL, name) == MKT_OK,
              "create level within limit");
        snprintf(parent, sizeof parent, "%s", rel);
    }
    check(mkt_library_create_category(&db, root, parent, "TooDeep") == MKT_ERR_DEPTH,
          "21st level rejected");
    check(!mkt_category_fs_exists(root, "Level1/Level2/Level3/Level4/Level5/Level6/Level7/Level8/Level9/Level10/Level11/Level12/Level13/Level14/Level15/Level16/Level17/Level18/Level19/Level20/TooDeep"),
          "rejected deep folder was not created");

    /* Books in the root folder have no category (category_id is NULL). */
    sqlite3_stmt *ins = NULL;
    check(mkt_db_prepare(&db, "INSERT INTO books(filename, rel_path, rel_path_key, format) "
                              "VALUES ('RootBook.pdf', 'RootBook.pdf', 'rootbook.pdf', 'pdf');", &ins) == MKT_OK,
          "prepare root-level book insert");
    check(sqlite3_step(ins) == SQLITE_DONE, "insert root-level book");
    sqlite3_finalize(ins);
#ifdef _WIN32
    char root_file[1200];
    snprintf(root_file, sizeof root_file, "%s/RootBook.PDF", root);
    check(write_text_file(root_file, "x"), "put a book directly in the root");
    snprintf(root_file, sizeof root_file, "%s/Notes.txt", root);
    check(write_text_file(root_file, "x"), "put an unsupported file in the root");
#endif
    check(mkt_book_filename_supported("a.pdf"), "pdf supported");
    check(mkt_book_filename_supported("A.DOC"), "doc supported, case-insensitive");
    check(mkt_book_filename_supported("b.Docx"), "docx supported, mixed case");
    check(mkt_book_filename_supported("c.ePub"), "epub supported, mixed case");
    check(!mkt_book_filename_supported("notes.txt"), "txt not supported");
    check(!mkt_book_filename_supported("pdf"), "name without dot not supported");

    /* Rename moves the real folder and updates descendants in the database. */
    long long fiction_id = category_id_for(&db, "Fiction");
    check(fiction_id != 0, "Fiction id found");
    check(mkt_library_rename_category(&db, root, fiction_id, "Stories") == MKT_OK,
          "rename Fiction to Stories");
    check(!mkt_category_fs_exists(root, "Fiction"), "old folder is gone");
    check(mkt_category_fs_exists(root, "Stories"), "new folder exists");
    check(mkt_category_fs_exists(root, "Stories/Sci-Fi"), "child folder moved with parent");
    check(category_rel_exists(&db, "Stories"), "renamed row exists");
    check(category_rel_exists(&db, "Stories/Sci-Fi"), "child row path updated");
    check(!category_rel_exists(&db, "Fiction/Sci-Fi"), "old child row path is gone");
    check(mkt_library_rename_category(&db, root, fiction_id, "علوم") == MKT_ERR_EXISTS,
          "rename onto existing name rejected");
    check(mkt_category_fs_exists(root, "Stories"), "folder unchanged after failed rename");
    check(mkt_library_rename_category(&db, root, fiction_id, "bad/name") == MKT_ERR_PATH,
          "rename to invalid name rejected");
    /* A book without a category keeps its path when a category is renamed. */
    {
        sqlite3_stmt *sel = NULL;
        bool unchanged = false;
        if (mkt_db_prepare(&db, "SELECT rel_path FROM books WHERE filename = 'RootBook.pdf';", &sel) == MKT_OK) {
            if (sqlite3_step(sel) == SQLITE_ROW) {
                const unsigned char *p = sqlite3_column_text(sel, 0);
                unchanged = p && strcmp((const char *)p, "RootBook.pdf") == 0;
            }
            sqlite3_finalize(sel);
        }
        check(unchanged, "uncategorized book path unchanged after category rename");
    }

    /* Delete: non-empty categories are never removed. */
    check(mkt_library_delete_category(&db, root, fiction_id) == MKT_ERR_NOT_EMPTY,
          "delete non-empty category rejected");
    check(mkt_category_fs_exists(root, "Stories"), "non-empty folder still exists");
    long long scifi_id = category_id_for(&db, "Stories/Sci-Fi");
    check(mkt_library_delete_category(&db, root, scifi_id) == MKT_OK,
          "delete empty subcategory succeeds");
    check(!mkt_category_fs_exists(root, "Stories/Sci-Fi"), "empty subcategory folder removed");
    check(mkt_library_create_category(&db, root, NULL, "HasFile") == MKT_OK,
          "create folder for file test");
#ifdef _WIN32
    char inner[1200];
    snprintf(inner, sizeof inner, "%s/HasFile/book.pdf", root);
    check(write_text_file(inner, "not a real pdf"), "put a file inside category");
    snprintf(inner, sizeof inner, "%s/HasFile/Inner.DOCX", root);
    check(write_text_file(inner, "x"), "put a mixed-case book in a subfolder");
    long long hasfile_id = category_id_for(&db, "HasFile");
    check(mkt_library_delete_category(&db, root, hasfile_id) == MKT_ERR_NOT_EMPTY,
          "folder with a file is not deleted");
    check(mkt_category_fs_exists(root, "HasFile"), "folder with file still exists");
    FILE *probe = fopen(inner, "rb");
    check(probe != NULL, "file inside category is untouched");
    if (probe) fclose(probe);
#endif
    check(mkt_library_delete_category(&db, root, fiction_id) == MKT_OK,
          "delete now-empty parent succeeds");
    check(!mkt_category_fs_exists(root, "Stories"), "empty parent folder removed");

    /* Refresh syncs external filesystem changes into the database. */
    long long science_id = category_id_for(&db, "علوم");
    wchar_t science_w[512];
    utf8_to_wide("test_library_tmp/root/علوم", science_w, 512);
    for (wchar_t *p = science_w; *p; p++) if (*p == L'/') *p = L'\\';
    check(RemoveDirectoryW(science_w) != 0, "remove Arabic folder outside the app");
    check(mkt_category_fs_create(root, "Manual") == MKT_OK, "create folder outside the app");
    check(mkt_library_refresh_categories(&db, root) == MKT_OK, "refresh categories");
    check(category_rel_exists(&db, "Manual"), "new outside folder indexed");
    check(!category_rel_exists(&db, "علوم"), "removed folder dropped from database");
    (void)science_id;

    /* Listing order and depth handling. */
    mkt_relpath_list list;
    check(mkt_category_fs_list(root, &list) == MKT_OK, "list folders");
    bool sorted = true;
    for (size_t i = 1; i < list.count; i++) {
        if (strcmp(list.items[i - 1], list.items[i]) > 0) sorted = false;
    }
    check(sorted, "listed folders are sorted");
    mkt_relpath_list_free(&list);

    mkt_category_list db_list;
    check(mkt_repo_categories_list(&db, &db_list) == MKT_OK, "list categories from database");
    for (size_t i = 0; i < db_list.count; i++) {
        check(db_list.items[i].name[0] != '\0', "category has a name");
    }
    mkt_category_list_free(&db_list);

#ifdef _WIN32
    /* Root-level books are counted but do not become categories. */
    size_t root_books = 99;
    check(mkt_category_fs_count_root_books(root, &root_books) == MKT_OK, "count root books");
    check(root_books == 1, "only the supported file directly in root is counted");
    check(mkt_library_refresh_categories(&db, root) == MKT_OK, "refresh with root files");
    check(!category_rel_exists(&db, "RootBook.pdf"), "root file is not a category");
    char root_book_path[1200];
    snprintf(root_book_path, sizeof root_book_path, "%s/RootBook.PDF", root);
    FILE *root_probe = fopen(root_book_path, "rb");
    check(root_probe != NULL, "root-level book file is untouched by category refresh");
    if (root_probe) fclose(root_probe);
#endif

    mkt_db_close(&db);

#ifdef _WIN32
    remove_tree_w(base_w);
#endif
    if (g_failures == 0) printf("test_library: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
