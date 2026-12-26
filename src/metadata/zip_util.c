#include "metadata/zip_util.h"

#include "metadata/meta_util.h"

#include <miniz.h>
#include <stdlib.h>
#include <string.h>

static int ascii_casecmp(const char *a, const char *b) {
    for (;; a++, b++) {
        unsigned char ca = (unsigned char)*a;
        unsigned char cb = (unsigned char)*b;
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
        if (ca != cb) return (int)ca - (int)cb;
        if (ca == 0) return 0;
    }
}

static int find_entry(mz_zip_archive *zip, const char *name) {
    int idx = mz_zip_reader_locate_file(zip, name, NULL, 0);
    if (idx >= 0) return idx;

    /* Case-insensitive fallback for archives that change part-name case. */
    mz_uint count = mz_zip_reader_get_num_files(zip);
    for (mz_uint i = 0; i < count; i++) {
        char entry[512];
        if (mz_zip_reader_get_filename(zip, i, entry, sizeof entry) == 0) continue;
        if (ascii_casecmp(entry, name) == 0) return (int)i;
    }
    return -1;
}

static bool open_zip(mz_zip_archive *zip, FILE **fp_out, const char *utf8_path) {
    memset(zip, 0, sizeof *zip);
    FILE *fp = mkt_meta_fopen(utf8_path);
    if (!fp) return false;
    if (!mz_zip_reader_init_cfile(zip, fp, 0, 0)) {
        fclose(fp);
        return false;
    }
    *fp_out = fp;
    return true;
}

bool mkt_zip_extract(const char *utf8_path, const char *entry_name,
                     size_t max_size, unsigned char **out, size_t *out_size) {
    if (out) *out = NULL;
    if (out_size) *out_size = 0;
    if (!utf8_path || !entry_name || !out || !out_size) return false;

    mz_zip_archive zip;
    FILE *fp = NULL;
    if (!open_zip(&zip, &fp, utf8_path)) return false;

    bool ok = false;
    int idx = find_entry(&zip, entry_name);
    if (idx >= 0 && !mz_zip_reader_is_file_a_directory(&zip, (mz_uint)idx)) {
        mz_zip_archive_file_stat stat;
        bool st_ok = mz_zip_reader_file_stat(&zip, (mz_uint)idx, &stat);
        if (st_ok && stat.m_uncomp_size <= (mz_uint64)max_size) {
            size_t got = 0;
            void *data = mz_zip_reader_extract_to_heap(&zip, (mz_uint)idx, &got, 0);
            if (data && got <= max_size) {
                *out = data;
                *out_size = got;
                ok = true;
            } else if (data) {
                mz_free(data);
            }
        }
    }
    mz_zip_reader_end(&zip);
    fclose(fp);
    return ok;
}

bool mkt_zip_has_entry(const char *utf8_path, const char *entry_name) {
    if (!utf8_path || !entry_name) return false;
    mz_zip_archive zip;
    FILE *fp = NULL;
    if (!open_zip(&zip, &fp, utf8_path)) return false;
    bool found = find_entry(&zip, entry_name) >= 0;
    mz_zip_reader_end(&zip);
    fclose(fp);
    return found;
}
