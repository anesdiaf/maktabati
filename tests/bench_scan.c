#include "library/library_root.h"
#include "library/scanner.h"
#include "platform/data_dir.h"
#include "storage/db.h"
#include "storage/migrate.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static bool mkdirs_utf8(const char *path) {
#ifdef _WIN32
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
    return CreateDirectoryW(wide, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
#else
    (void)path;
    return false;
#endif
}

static bool write_empty_file(const char *path) {
#ifdef _WIN32
    wchar_t wide[1400];
    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1400) <= 0) return false;
    HANDLE h = CreateFileW(wide, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
#else
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fclose(f);
    return true;
#endif
}

int main(void) {
    const char *base = "bench_scan_tmp";
    const char *root = "bench_scan_tmp/root";
    const char *db_path = "bench_scan_tmp/scan.db";

#ifdef _WIN32
    _putenv_s("MAKTABATI_DATA_DIR", "bench_scan_tmp/data");
    wchar_t base_w[512];
    MultiByteToWideChar(CP_UTF8, 0, base, -1, base_w, 512);
    /* remove tree */
    {
        wchar_t pattern[1400];
        swprintf(pattern, 1400, L"%ls\\*", base_w);
        WIN32_FIND_DATAW data;
        HANDLE find = FindFirstFileW(pattern, &data);
        if (find != INVALID_HANDLE_VALUE) {
            do {
                if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;
                wchar_t child[1400];
                swprintf(child, 1400, L"%ls\\%ls", base_w, data.cFileName);
                if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                    /* shallow remove */
                } else DeleteFileW(child);
            } while (FindNextFileW(find, &data));
            FindClose(find);
        }
        RemoveDirectoryW(base_w);
    }
#else
    setenv("MAKTABATI_DATA_DIR", "bench_scan_tmp/data", 1);
#endif
    remove(db_path);

    if (!mkdirs_utf8(base) || !mkdirs_utf8(root)) {
        printf("FAIL: create dirs\n");
        return 1;
    }

    const int N = 8000;
    for (int i = 0; i < N; i++) {
        char path[512];
        snprintf(path, sizeof path, "%s/book_%05d.pdf", root, i);
        if (!write_empty_file(path)) {
            printf("FAIL: write file %d\n", i);
            return 1;
        }
    }
    printf("created %d files\n", N);

    mkt_db db;
    memset(&db, 0, sizeof db);
    if (mkt_db_open(&db, db_path) != MKT_OK) {
        printf("FAIL: open db\n");
        return 1;
    }
    if (mkt_migrate(&db, "bench_scan_tmp/backups") != MKT_OK) {
        printf("FAIL: migrate\n");
        mkt_db_close(&db);
        return 1;
    }
    if (mkt_library_set_root(&db, root) != MKT_OK) {
        printf("FAIL: set root\n");
        mkt_db_close(&db);
        return 1;
    }

    mkt_scan_report report;
    memset(&report, 0, sizeof report);
    mkt_scan_hooks hooks;
    memset(&hooks, 0, sizeof hooks);

    LARGE_INTEGER freq, t0, t1;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);

    printf("starting discover\n"); fflush(stdout);
    mkt_error err = mkt_scan_discover(&db, root, &hooks, &report);
    printf("discover done: added=%d\n", (int)report.books_added); fflush(stdout);
    printf("starting enrich\n"); fflush(stdout);
    mkt_error err2 = mkt_scan_enrich(&db, root, &hooks, &report);
    printf("enrich done: err=%d\n", (int)err2); fflush(stdout);

    QueryPerformanceCounter(&t1);
    double elapsed = (double)(t1.QuadPart - t0.QuadPart) / (double)freq.QuadPart;

    printf("scan result: discover_err=%d enrich_err=%d added=%d unchanged=%d missing=%d errors=%d cancelled=%d\n",
           (int)err, (int)err2, (int)report.books_added, (int)report.books_unchanged,
           (int)report.books_missing, (int)report.errors, (int)report.cancelled);
    printf("BENCHMARK: scanned %d files in %.3f seconds (%.1f files/sec)\n",
           N, elapsed, N / elapsed);

    mkt_db_close(&db);
    return 0;
}