#include "library/library_root.h"
#include "library/scan_job.h"
#include "library/scanner.h"
#include "library/watcher.h"
#include "platform/data_dir.h"
#include "platform/win_path.h"
#include "storage/db.h"
#include "storage/migrate.h"

#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <direct.h>
#endif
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
    if (!mkt_win32_utf8_to_wide(path, wide, 1400)) return false;
    FILE *f = _wfopen(wide, L"wb");
    if (!f) return false;
    fputs(text, f);
    fclose(f);
    return true;
}

static bool delete_file_utf8(const char *path) {
    wchar_t wide[1400];
    if (!mkt_win32_utf8_to_wide(path, wide, 1400)) return false;
    return DeleteFileW(wide) != 0;
}

static bool mkdirs_utf8(const char *path) {
    wchar_t wide[1400];
    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1400) <= 0) return false;
    for (wchar_t *p = wide; *p; p++) {
        if (*p == L'/' || *p == L'\\') {
            wchar_t saved = *p;
            *p = L'\0';
            if (wide[0]) CreateDirectoryW(wide, NULL);
            *p = saved;
        }
    }
    wchar_t final_path[1400];
    wcsncpy(final_path, wide, 1399);
    final_path[1399] = L'\0';
    for (wchar_t *p = final_path; *p; p++) {
        if (*p == L'/') *p = L'\\';
    }
    if (wcslen(final_path) >= 260 && wcsncmp(final_path, L"\\\\?\\", 4) != 0) {
        if (final_path[1] == L':' || final_path[1] == L'?') {
            /* drive letter path */
            memmove(final_path + 4, final_path, (wcslen(final_path) + 1) * sizeof(wchar_t));
            memcpy(final_path, L"\\\\?\\", 4 * sizeof(wchar_t));
        }
    }
    return CreateDirectoryW(final_path, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
}
#endif

static int count_books(mkt_db *db) {
    sqlite3_stmt *stmt = NULL;
    int count = -1;
    if (mkt_db_prepare(db, "SELECT COUNT(*) FROM books;", &stmt) == MKT_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) count = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);
    }
    return count;
}

static bool book_has_category(mkt_db *db, const char *rel_path) {
    sqlite3_stmt *stmt = NULL;
    bool has = false;
    if (mkt_db_prepare(db, "SELECT category_id IS NOT NULL FROM books WHERE rel_path = ?1;", &stmt) == MKT_OK) {
        sqlite3_bind_text(stmt, 1, rel_path, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) == SQLITE_ROW) has = sqlite3_column_int(stmt, 0) != 0;
        sqlite3_finalize(stmt);
    }
    return has;
}

static bool book_exists(mkt_db *db, const char *rel_path) {
    sqlite3_stmt *stmt = NULL;
    bool found = false;
    if (mkt_db_prepare(db, "SELECT 1 FROM books WHERE rel_path = ?1;", &stmt) == MKT_OK) {
        sqlite3_bind_text(stmt, 1, rel_path, -1, SQLITE_TRANSIENT);
        found = sqlite3_step(stmt) == SQLITE_ROW;
        sqlite3_finalize(stmt);
    }
    return found;
}

static bool book_format_is(mkt_db *db, const char *rel_path, const char *format) {
    sqlite3_stmt *stmt = NULL;
    bool ok = false;
    if (mkt_db_prepare(db, "SELECT format FROM books WHERE rel_path = ?1;", &stmt) == MKT_OK) {
        sqlite3_bind_text(stmt, 1, rel_path, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            const unsigned char *t = sqlite3_column_text(stmt, 0);
            ok = t && strcmp((const char *)t, format) == 0;
        }
        sqlite3_finalize(stmt);
    }
    return ok;
}

static bool book_is_missing(mkt_db *db, const char *rel_path, bool *is_missing) {
    sqlite3_stmt *stmt = NULL;
    bool found = false;
    if (mkt_db_prepare(db, "SELECT missing_at IS NOT NULL FROM books WHERE rel_path = ?1;", &stmt) == MKT_OK) {
        sqlite3_bind_text(stmt, 1, rel_path, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            found = true;
            if (is_missing) *is_missing = sqlite3_column_int(stmt, 0) != 0;
        }
        sqlite3_finalize(stmt);
    }
    return found;
}

static void utf8_to_wide(const char *utf8, wchar_t *out, int cap) {
#ifdef _WIN32
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, cap);
#else
    (void)utf8;
    (void)out;
    (void)cap;
#endif
}

/* Hook that counts progress calls and cancels after a limit. */
typedef struct cancel_hook {
    int calls;
    int cancel_after;
} cancel_hook;

static void on_progress(void *user, const mkt_scan_report *report) {
    (void)report;
    cancel_hook *h = user;
    h->calls++;
}

static bool should_cancel(void *user) {
    cancel_hook *h = user;
    return h->cancel_after >= 0 && h->calls >= h->cancel_after;
}

int main(void) {
    const char *base = "test_scan_tmp";
    const char *root = "test_scan_tmp/root";
    const char *db_path = "test_scan_tmp/scan.db";
#ifdef _WIN32
    _putenv_s("MAKTABATI_DATA_DIR", "test_scan_tmp/data");
#else
    setenv("MAKTABATI_DATA_DIR", "test_scan_tmp/data", 1);
#endif

#ifdef _WIN32
    wchar_t base_w[512];
    utf8_to_wide(base, base_w, 512);
    remove_tree_w(base_w);
#endif
    remove(db_path);
    char side[512];
    snprintf(side, sizeof side, "%s-wal", db_path);
    remove(side);
    snprintf(side, sizeof side, "%s-shm", db_path);
    remove(side);

    check(mkt_dir_create(base), "create temp base");
    check(mkt_dir_create(root), "create library root");

#ifdef _WIN32
    check(mkdirs_utf8("test_scan_tmp/root/Fiction/Sci-Fi"), "create nested folders");
    check(mkdirs_utf8("test_scan_tmp/root/Empty"), "create empty folder");
    check(mkdirs_utf8("test_scan_tmp/root/\xD8\xB9\xD9\x84\xD9\x88\xD9\x85"), "create Arabic folder");

    check(write_file_utf8("test_scan_tmp/root/rootbook.PDF", "12345"), "write root book");
    check(write_file_utf8("test_scan_tmp/root/Notes.txt", "notes"), "write unsupported file");
    check(write_file_utf8("test_scan_tmp/root/Fiction/story.doc", "doc"), "write doc book");
    check(write_file_utf8("test_scan_tmp/root/Fiction/Sci-Fi/novel.EPUB", "epub"), "write epub book");
    check(write_file_utf8("test_scan_tmp/root/Fiction/Sci-Fi/cover.jpg", "jpg"), "write ignored image");
    check(write_file_utf8("test_scan_tmp/root/\xD8\xB9\xD9\x84\xD9\x88\xD9\x85/\xD9\x83\xD8\xAA\xD8\xA7\xD8\xA8.docx", "docx"),
          "write Arabic-path docx");
#endif

    mkt_db db;
    check(mkt_db_open(&db, db_path) == MKT_OK, "open scan test database");
    check(mkt_migrate(&db, "test_scan_tmp/backups") == MKT_OK, "migrate database");
    check(mkt_library_set_root(&db, root) == MKT_OK, "set library root");

    /* Invalid root is rejected. */
    mkt_scan_report rep;
    check(mkt_scan_library(&db, "test_scan_tmp/missing_root", NULL, &rep) == MKT_ERR_NOT_FOUND,
          "missing root rejected");

#ifdef _WIN32
    /* First scan: mixed-case extensions, nested folders, root file, unsupported files. */
    cancel_hook hook = { 0, -1 };
    mkt_scan_hooks hooks = { on_progress, should_cancel, &hook };
    check(mkt_scan_library(&db, root, &hooks, &rep) == MKT_OK, "first scan completes");
    check(!rep.cancelled, "first scan not cancelled");
    check(rep.files_found == 4, "first scan finds 4 supported files");
    check(rep.books_added == 4, "first scan adds 4 books");
    check(rep.books_updated == 0, "first scan updates 0 books");
    check(rep.books_unchanged == 0, "first scan has 0 unchanged books");
    check(rep.books_missing == 0, "first scan has 0 missing books");
    check(rep.errors == 0, "first scan has no errors");
    check(hook.calls > 0, "progress hook was called");
    check(count_books(&db) == 4, "database has 4 books");
    check(book_exists(&db, "rootbook.PDF"), "root book recorded");
    check(!book_has_category(&db, "rootbook.PDF"), "root book has no category");
    check(book_format_is(&db, "rootbook.PDF", "pdf"), "upper-case extension format");
    check(book_has_category(&db, "Fiction/story.doc"), "nested book has category");
    check(book_format_is(&db, "Fiction/story.doc", "doc"), "doc format");
    check(book_format_is(&db, "Fiction/Sci-Fi/novel.EPUB", "epub"), "mixed-case epub format");
    check(book_exists(&db, "\xD8\xB9\xD9\x84\xD9\x88\xD9\x85/\xD9\x83\xD8\xAA\xD8\xA7\xD8\xA8.docx"),
          "Unicode path book recorded");
    check(!book_exists(&db, "Notes.txt"), "unsupported file ignored");
    check(!book_exists(&db, "Fiction/Sci-Fi/cover.jpg"), "unsupported nested file ignored");

    /* Repeat scan: incremental, no duplicates. */
    memset(&hook, 0, sizeof hook);
    hook.cancel_after = -1;
    check(mkt_scan_library(&db, root, &hooks, &rep) == MKT_OK, "second scan completes");
    check(rep.files_found == 4, "second scan finds 4 files");
    check(rep.books_added == 0, "second scan adds nothing");
    check(rep.books_updated == 0, "second scan updates nothing");
    check(rep.books_unchanged == 4, "second scan leaves 4 unchanged");
    check(count_books(&db) == 4, "repeat scan creates no duplicates");

    /* Changed file updates one record. */
    check(write_file_utf8("test_scan_tmp/root/Fiction/story.doc", "a longer doc body"), "modify doc book");
    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK, "scan after change completes");
    check(rep.books_updated == 1, "changed file counted as updated");
    check(rep.books_added == 0, "changed file not re-added");
    check(rep.books_unchanged == 3, "unchanged files counted");
    check(count_books(&db) == 4, "changed file keeps one record");

    /* Deleted file is marked missing, not deleted from the database. */
    check(delete_file_utf8("test_scan_tmp/root/rootbook.PDF"), "delete root book on disk");
    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK, "scan after delete completes");
    check(rep.books_missing == 1, "one missing book reported");
    check(rep.errors == 0, "missing file is not an error");
    check(count_books(&db) == 4, "missing book record kept");
    bool is_missing = false;
    check(book_is_missing(&db, "rootbook.PDF", &is_missing) && is_missing, "deleted book marked missing");

    /* A second scan keeps it missing without changes. */
    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK, "repeat scan with missing book");
    check(rep.books_missing == 1 && rep.books_updated == 0 && rep.books_added == 0,
          "stays missing without changes");

    /* Restored file clears the missing state. */
    check(write_file_utf8("test_scan_tmp/root/rootbook.PDF", "back again"), "restore root book");
    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK, "scan after restore completes");
    check(rep.books_missing == 0, "no missing book after restore");
    check(rep.books_updated == 1, "restored file updated");
    check(book_is_missing(&db, "rootbook.PDF", &is_missing) && !is_missing, "restored book not missing");

    /* Folder deeper than the 20-level cap is skipped with an error; the scan continues. */
    char deep_dir[1024] = "test_scan_tmp/root";
    for (int i = 1; i <= 21; i++) {
        char next[1024];
        snprintf(next, sizeof next, "%s/Deep%d", deep_dir, i);
        snprintf(deep_dir, sizeof deep_dir, "%s", next);
        check(mkdirs_utf8(deep_dir), "create deep folder");
    }
    char deep_book[1200];
    snprintf(deep_book, sizeof deep_book, "%s/hidden.pdf", deep_dir);
    check(write_file_utf8(deep_book, "deep"), "write book in too-deep folder");
    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK, "scan with too-deep folder completes");
    check(rep.errors >= 1, "too-deep folder recorded as error");
    check(rep.last_error[0] != '\0', "too-deep folder gives a message");
    check(rep.files_found == 4, "scan continues after depth error");
    check(count_books(&db) == 4, "book in too-deep folder not indexed");

    /* A book in a folder with a long path (>260 chars) is still scanned. */
    {
        char cwd[1024];
        if (_getcwd(cwd, sizeof cwd)) {
            char longroot[1200];
            snprintf(longroot, sizeof longroot, "%s/test_scan_tmp/longroot", cwd);
            check(mkdirs_utf8(longroot), "create long root");
            char long_name[250];
            memset(long_name, 'a', sizeof long_name - 1);
            long_name[sizeof long_name - 1] = '\0';
            char long_dir[1400];
            snprintf(long_dir, sizeof long_dir, "%s/%s", longroot, long_name);
            check(mkdirs_utf8(long_dir), "create long-named folder");
            char long_book[1500];
            snprintf(long_book, sizeof long_book, "%s/deepbook.pdf", long_dir);
            check(write_file_utf8(long_book, "long path book"), "write book in long path");
            /* Separate db for the absolute root. */
            char long_db[1200];
            snprintf(long_db, sizeof long_db, "%s/test_scan_tmp/long.db", cwd);
            mkt_db ldb;
            check(mkt_db_open(&ldb, long_db) == MKT_OK, "open long-path db");
            check(mkt_migrate(&ldb, "test_scan_tmp/backups") == MKT_OK, "migrate long-path db");
            check(mkt_library_set_root(&ldb, longroot) == MKT_OK, "set long-path root");
            mkt_scan_report lrep;
            check(mkt_scan_library(&ldb, longroot, NULL, &lrep) == MKT_OK, "scan long path completes");
            check(lrep.files_found == 1, "long-path scan finds the book");
            check(lrep.books_added == 1, "long-path book added");
            mkt_db_close(&ldb);
        }
    }

    /* Cancelled scan keeps what it found and does not mark missing files. */
    check(delete_file_utf8("test_scan_tmp/root/Fiction/story.doc"), "delete doc book before cancel test");
    cancel_hook cancel_early = { 0, 0 };
    mkt_scan_hooks cancel_hooks = { on_progress, should_cancel, &cancel_early };
    check(mkt_scan_library(&db, root, &cancel_hooks, &rep) == MKT_OK, "cancelled scan returns OK");
    check(rep.cancelled, "scan reports cancelled");
    check(rep.books_missing == 0, "cancelled scan marks nothing missing");
    check(book_is_missing(&db, "Fiction/story.doc", &is_missing) && !is_missing,
          "deleted book not marked missing by cancelled scan");
    check(write_file_utf8("test_scan_tmp/root/Fiction/story.doc", "a longer doc body"),
          "restore doc book after cancel test");
    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK && rep.books_missing == 0 &&
          rep.books_updated == 1 && rep.books_added == 0 && count_books(&db) == 4,
          "restored book found once after cancel test");

    /* Background job with its own database connection. */
    mkt_scan_job *job = mkt_scan_job_start(db_path, root);
    check(job != NULL, "background scan job starts");
    if (job) {
        bool finished = false;
        int spins = 0;
        mkt_error result = MKT_ERR_IO;
        while (!finished && spins++ < 1000) {
            mkt_scan_job_snapshot(job, &rep, &finished, &result);
            if (!finished) Sleep(10);
        }
        check(finished, "background scan finishes");
        check(result == MKT_OK, "background scan result OK");
        check(rep.cancelled == false, "background scan not cancelled");
        check(rep.files_found == 4, "background scan finds 4 files");
        check(rep.books_unchanged == 4, "background scan sees unchanged books");
        check(count_books(&db) == 4, "background scan keeps 4 records");
        mkt_scan_job_free(job);
    }

    /* Real-time folder watcher: new, edited, and removed files. */
    mkt_fs_watcher *watcher = mkt_fs_watcher_start(root);
    check(watcher != NULL, "watcher starts");
    if (watcher) {
        check(mkt_fs_watcher_running(watcher), "watcher is running");
        check(!mkt_fs_watcher_take_change(watcher), "no change before any edit");
        check(write_file_utf8("test_scan_tmp/root/watched.pdf", "one"), "add watched file");
        bool got = false;
        for (int spins = 0; spins < 400 && !got; spins++) {
            if (mkt_fs_watcher_take_change(watcher)) got = true;
            else Sleep(10);
        }
        check(got, "watcher reports a new file");
        check(!mkt_fs_watcher_take_change(watcher), "change flag clears after taking it");
        Sleep(60);
        check(write_file_utf8("test_scan_tmp/root/watched.pdf", "changed content"), "edit watched file");
        got = false;
        for (int spins = 0; spins < 500 && !got; spins++) {
            if (mkt_fs_watcher_take_change(watcher)) got = true;
            else Sleep(10);
        }
        check(got, "watcher reports an edited file");
        Sleep(60);
        check(delete_file_utf8("test_scan_tmp/root/watched.pdf"), "remove watched file");
        got = false;
        for (int spins = 0; spins < 500 && !got; spins++) {
            if (mkt_fs_watcher_take_change(watcher)) got = true;
            else Sleep(10);
        }
        check(got, "watcher reports a removed file");
        /* Pausing discards changes made while a scan runs. */
        mkt_fs_watcher_pause(watcher, true);
        Sleep(60);
        check(write_file_utf8("test_scan_tmp/root/paused.pdf", "paused"), "add paused file");
        bool paused_got = false;
        for (int spins = 0; spins < 100 && !paused_got; spins++) {
            if (mkt_fs_watcher_take_change(watcher)) paused_got = true;
            else Sleep(10);
        }
        check(!paused_got, "paused watcher does not report changes");
        mkt_fs_watcher_pause(watcher, false);
        Sleep(60);
        check(delete_file_utf8("test_scan_tmp/root/paused.pdf"), "remove paused file");
        bool resumed_got = false;
        for (int spins = 0; spins < 400 && !resumed_got; spins++) {
            if (mkt_fs_watcher_take_change(watcher)) resumed_got = true;
            else Sleep(10);
        }
        check(resumed_got, "resumed watcher reports changes again");
        mkt_fs_watcher_free(watcher);
    }
#else
    (void)hooks;
#endif

    mkt_db_close(&db);
#ifdef _WIN32
    remove_tree_w(base_w);
#endif
    if (g_failures == 0) printf("test_scan: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
