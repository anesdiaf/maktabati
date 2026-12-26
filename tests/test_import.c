#include "library/import_job.h"
#include "library/importer.h"
#include "library/library_root.h"
#include "platform/data_dir.h"
#include "storage/db.h"
#include "storage/migrate.h"

#include <stdio.h>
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
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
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

int main(void) {
    const char *base = "test_import_tmp";
    const char *root = "test_import_tmp/root";
    const char *src = "test_import_tmp/src";

#ifdef _WIN32
    wchar_t base_w[512];
    utf8_to_wide(base, base_w, 512);
    remove_tree_w(base_w);
#endif
    check(mkt_dir_create(base), "create temp base");
    check(mkt_dir_create(root), "create root");
    check(mkt_dir_create(src), "create source folder");

#ifdef _WIN32
    check(make_dirs("test_import_tmp/root/Fiction/Sci-Fi"), "create category folders");
    check(write_file_utf8("test_import_tmp/src/a.pdf", "aaa"), "write source a.pdf");
    check(write_file_utf8("test_import_tmp/src/b.epub", "bbb"), "write source b.epub");
    check(write_file_utf8("test_import_tmp/src/Photo.JPG", "jpg"), "write unsupported image");
    check(write_file_utf8("test_import_tmp/src/existing.pdf", "new content"), "write existing.pdf source");
    check(write_file_utf8("test_import_tmp/root/Fiction/existing.pdf", "original"), "write existing destination");
    check(write_file_utf8("test_import_tmp/src/\xD8\xB9\xD9\x84\xD9\x88\xD9\x85.docx", "arabic"),
          "write Unicode source file");

    mkt_import_result res;

    /* Copy into a nested category: source stays, destination appears. */
    check(mkt_import_file(root, "Fiction/Sci-Fi", "test_import_tmp/src/a.pdf",
                          MKT_IMPORT_COPY, MKT_IMPORT_KEEP_BOTH, &res) == MKT_OK,
          "copy into nested category");
    check(!res.renamed, "first copy keeps its name");
    check(strcmp(res.dest_filename, "a.pdf") == 0, "destination filename a.pdf");
    check(strcmp(res.dest_rel_path, "Fiction/Sci-Fi/a.pdf") == 0, "destination relative path");
    check(file_exists_utf8("test_import_tmp/src/a.pdf"), "copy keeps the source file");
    char content[64] = "";
    check(file_exists_utf8("test_import_tmp/root/Fiction/Sci-Fi/a.pdf"), "copied file exists");
    check(read_file_utf8("test_import_tmp/root/Fiction/Sci-Fi/a.pdf", content, sizeof content) &&
          strcmp(content, "aaa") == 0, "copied file has the same content");

    /* Same source again: collision-safe name, no overwrite. */
    check(mkt_import_file(root, "Fiction/Sci-Fi", "test_import_tmp/src/a.pdf",
                          MKT_IMPORT_COPY, MKT_IMPORT_KEEP_BOTH, &res) == MKT_OK,
          "second copy with name clash");
    check(res.renamed, "name clash marked as renamed");
    check(strcmp(res.dest_filename, "a (2).pdf") == 0, "clash gets 'a (2).pdf'");
    check(read_file_utf8("test_import_tmp/root/Fiction/Sci-Fi/a.pdf", content, sizeof content) &&
          strcmp(content, "aaa") == 0, "first destination unchanged after clash");

    /* Collision check helper finds the existing destination file. */
    check(mkt_import_dest_exists(root, "Fiction", "test_import_tmp/src/existing.pdf"),
          "dest exists detects a name clash");
    check(!mkt_import_dest_exists(root, "Fiction", "test_import_tmp/src/a.pdf"),
          "dest exists is false for a new name");
    check(!mkt_import_dest_exists(root, "NoSuchCategory", "test_import_tmp/src/existing.pdf"),
          "dest exists is false for a missing folder");

    /* Import into the root folder (no category). */
    check(mkt_import_file(root, NULL, "test_import_tmp/src/a.pdf",
                          MKT_IMPORT_COPY, MKT_IMPORT_KEEP_BOTH, &res) == MKT_OK,
          "copy into library root");
    check(strcmp(res.dest_rel_path, "a.pdf") == 0, "root destination path");
    check(mkt_import_file(root, "", "test_import_tmp/src/a.pdf",
                          MKT_IMPORT_COPY, MKT_IMPORT_KEEP_BOTH, &res) == MKT_OK && res.renamed,
          "second root copy gets a free name");

    /* Move: the source file is removed after a safe copy. */
    check(mkt_import_file(root, "Fiction", "test_import_tmp/src/b.epub",
                          MKT_IMPORT_MOVE, MKT_IMPORT_KEEP_BOTH, &res) == MKT_OK,
          "move into category");
    check(!file_exists_utf8("test_import_tmp/src/b.epub"), "move removes the source");
    check(file_exists_utf8("test_import_tmp/root/Fiction/b.epub"), "moved file exists in category");
    check(read_file_utf8("test_import_tmp/root/Fiction/b.epub", content, sizeof content) &&
          strcmp(content, "bbb") == 0, "moved file has the same content");

    /* Existing destination is never overwritten by default. */
    check(mkt_import_file(root, "Fiction", "test_import_tmp/src/existing.pdf",
                          MKT_IMPORT_COPY, MKT_IMPORT_KEEP_BOTH, &res) == MKT_OK,
          "import file with clashing name");
    check(strcmp(res.dest_filename, "existing (2).pdf") == 0, "clash keeps both files");
    check(read_file_utf8("test_import_tmp/root/Fiction/existing.pdf", content, sizeof content) &&
          strcmp(content, "original") == 0, "existing destination content untouched");
    check(read_file_utf8("test_import_tmp/root/Fiction/existing (2).pdf", content, sizeof content) &&
          strcmp(content, "new content") == 0, "renamed copy has the new content");

    /* Overwrite replaces the existing destination and keeps the source on copy. */
    check(write_file_utf8("test_import_tmp/src/existing.pdf", "replaced"),
          "update source existing.pdf");
    check(mkt_import_file(root, "Fiction", "test_import_tmp/src/existing.pdf",
                          MKT_IMPORT_COPY, MKT_IMPORT_OVERWRITE, &res) == MKT_OK,
          "overwrite copy succeeds");
    check(!res.renamed && strcmp(res.dest_filename, "existing.pdf") == 0,
          "overwrite keeps the original name");
    check(read_file_utf8("test_import_tmp/root/Fiction/existing.pdf", content, sizeof content) &&
          strcmp(content, "replaced") == 0, "overwrite replaces the destination content");
    check(file_exists_utf8("test_import_tmp/src/existing.pdf"), "overwrite copy keeps the source");
    check(!file_exists_utf8("test_import_tmp/root/Fiction/existing (3).pdf"),
          "overwrite does not create another numbered copy");

    /* Overwrite with move removes the source. */
    check(mkt_import_file(root, "Fiction", "test_import_tmp/src/existing.pdf",
                          MKT_IMPORT_MOVE, MKT_IMPORT_OVERWRITE, &res) == MKT_OK,
          "overwrite move succeeds");
    check(!file_exists_utf8("test_import_tmp/src/existing.pdf"),
          "overwrite move removes the source");

    /* Importing a file onto itself does nothing and never deletes it. */
    check(mkt_import_file(root, "Fiction", "test_import_tmp/root/Fiction/b.epub",
                          MKT_IMPORT_MOVE, MKT_IMPORT_OVERWRITE, &res) == MKT_OK,
          "same-file overwrite move succeeds");
    check(file_exists_utf8("test_import_tmp/root/Fiction/b.epub"),
          "same-file move keeps the file");

    /* Unicode names and folders. */
    check(mkt_import_file(root, NULL, "test_import_tmp/src/\xD8\xB9\xD9\x84\xD9\x88\xD9\x85.docx",
                          MKT_IMPORT_COPY, MKT_IMPORT_KEEP_BOTH, &res) == MKT_OK,
          "Unicode file import");
    check(strcmp(res.dest_filename, "\xD8\xB9\xD9\x84\xD9\x88\xD9\x85.docx") == 0,
          "Unicode filename preserved");
    check(file_exists_utf8("test_import_tmp/root/\xD8\xB9\xD9\x84\xD9\x88\xD9\x85.docx"),
          "Unicode file exists in root");

    /* Rejected cases preserve the source and create nothing. */
    check(mkt_import_file(root, "Fiction", "test_import_tmp/src/Photo.JPG",
                          MKT_IMPORT_COPY, MKT_IMPORT_KEEP_BOTH, &res) == MKT_ERR_UNSUPPORTED,
          "unsupported extension rejected");
    check(file_exists_utf8("test_import_tmp/src/Photo.JPG"), "unsupported source preserved");
    check(!file_exists_utf8("test_import_tmp/root/Fiction/Photo.JPG"), "unsupported file not placed");
    check(mkt_import_file(root, "Fiction", "test_import_tmp/src/missing.pdf",
                          MKT_IMPORT_MOVE, MKT_IMPORT_KEEP_BOTH, &res) == MKT_ERR_NOT_FOUND,
          "missing source rejected");
    check(mkt_import_file(root, "NoSuchCategory", "test_import_tmp/src/a.pdf",
                          MKT_IMPORT_MOVE, MKT_IMPORT_KEEP_BOTH, &res) == MKT_ERR_NOT_FOUND,
          "missing destination category rejected");
    check(file_exists_utf8("test_import_tmp/src/a.pdf"), "source kept after failed move");
    check(mkt_import_file(root, "../outside", "test_import_tmp/src/a.pdf",
                          MKT_IMPORT_COPY, MKT_IMPORT_KEEP_BOTH, &res) == MKT_ERR_PATH,
          "invalid destination path rejected");
    check(mkt_import_file("test_import_tmp/missing_root", "Fiction", "test_import_tmp/src/a.pdf",
                          MKT_IMPORT_COPY, MKT_IMPORT_KEEP_BOTH, &res) == MKT_ERR_NOT_FOUND,
          "missing root rejected");
    check(mkt_import_file(root, "Fiction", "test_import_tmp/src/a.pdf",
                          MKT_IMPORT_COPY, MKT_IMPORT_KEEP_BOTH, NULL) == MKT_OK,
          "import works without result pointer");
    check(mkt_import_file(root, "Fiction", "test_import_tmp/src/a.pdf",
                          MKT_IMPORT_COPY, MKT_IMPORT_SKIP, &res) == MKT_ERR_UNSUPPORTED,
          "skip is handled by the job, not the single-file importer");

    /* Background import: one new copy, one overwrite, one skipped, one failure. */
    const char *batch[] = {
        "test_import_tmp/src/a.pdf",
        "test_import_tmp/src/existing.pdf",
        "test_import_tmp/src/Photo.JPG"
    };
    const mkt_import_conflict batch_conflicts[] = {
        MKT_IMPORT_KEEP_BOTH, MKT_IMPORT_SKIP, MKT_IMPORT_KEEP_BOTH
    };
    mkt_import_job *job = mkt_import_job_start(root, "Fiction", MKT_IMPORT_COPY,
                                               batch, batch_conflicts, 3);
    check(job != NULL, "import job starts");
    if (job) {
        mkt_import_report rep;
        memset(&rep, 0, sizeof rep);
        bool finished = false;
        for (int spins = 0; spins < 500 && !finished; spins++) {
            mkt_import_job_snapshot(job, &rep, &finished);
            if (!finished) Sleep(10);
        }
        check(finished, "import job finishes");
        check(rep.total == 3 && rep.done == 3, "import job reports counts");
        check(rep.succeeded == 1, "import job reports one success");
        check(rep.skipped == 1, "import job reports one skipped file");
        check(rep.failed == 1, "import job reports one failure");
        check(rep.last_error == MKT_ERR_UNSUPPORTED, "import job reports the failure reason");
        mkt_import_job_free(job);
    }

    /* Background job with NULL conflicts keeps both files. */
    const char *copy_batch[] = { "test_import_tmp/src/a.pdf" };
    job = mkt_import_job_start(root, "Fiction", MKT_IMPORT_COPY, copy_batch, NULL, 1);
    check(job != NULL, "import job starts without conflicts");
    if (job) {
        mkt_import_report rep;
        memset(&rep, 0, sizeof rep);
        bool finished = false;
        for (int spins = 0; spins < 500 && !finished; spins++) {
            mkt_import_job_snapshot(job, &rep, &finished);
            if (!finished) Sleep(10);
        }
        check(finished && rep.succeeded == 1 && rep.failed == 0,
              "import job finishes without conflicts");
        mkt_import_job_free(job);
    }
#endif

    if (g_failures == 0) printf("test_import: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
