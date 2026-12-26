#include "metadata/metadata.h"

#include "metadata/meta_util.h"

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/* Minimal read-only reader for OLE2 compound files (.doc) that extracts the
 * SummaryInformation property set. No macros or active content are touched. */

#define OLE_ENDOFCHAIN 0xFFFFFFFEu
#define OLE_FREESECT 0xFFFFFFFFu
#define OLE_STREAM_MAX (2u * 1024u * 1024u)
#define OLE_ROOT_MAX (32u * 1024u * 1024u)
#define OLE_DIR_MAX (2u * 1024u * 1024u)

static uint16_t rd16(const unsigned char *p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t rd64(const unsigned char *p) {
    return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32);
}

static bool seek64(FILE *f, uint64_t off) {
#ifdef _WIN32
    return _fseeki64(f, (__int64)off, SEEK_SET) == 0;
#else
    return off <= (uint64_t)LONG_MAX && fseek(f, (long)off, SEEK_SET) == 0;
#endif
}

static bool read_at(FILE *f, uint64_t off, void *buf, size_t len) {
    if (!seek64(f, off)) return false;
    return fread(buf, 1, len, f) == len;
}

typedef struct ole {
    FILE *f;
    unsigned sector_size;
    unsigned mini_sector_size;
    uint32_t cutoff;
    uint32_t *fat;
    size_t fat_count; /* number of FAT entries */
    uint32_t *minifat;
    size_t minifat_count;
    unsigned char *dir;
    size_t dir_size;
    uint32_t root_start;
    uint64_t root_size;
} ole;

static void ole_free(ole *o) {
    free(o->fat);
    free(o->minifat);
    free(o->dir);
    if (o->f) fclose(o->f);
    memset(o, 0, sizeof *o);
}

static bool sector_ok(const ole *o, uint32_t sector) {
    return (size_t)sector < o->fat_count;
}

static uint32_t fat_next(const ole *o, uint32_t sector) {
    if (!sector_ok(o, sector)) return OLE_ENDOFCHAIN;
    return o->fat[sector];
}

/* Read a stream that uses the regular FAT chain. */
static unsigned char *read_chain(const ole *o, uint32_t start, uint64_t size, size_t max_size) {
    if (size == 0 || size > max_size) return NULL;
    unsigned char *buf = malloc((size_t)size);
    if (!buf) return NULL;
    uint64_t done = 0;
    uint32_t sector = start;
    size_t guard = 0;
    while (done < size) {
        if (!sector_ok(o, sector) || guard++ > o->fat_count) {
            free(buf);
            return NULL;
        }
        size_t chunk = o->sector_size;
        if ((uint64_t)chunk > size - done) chunk = (size_t)(size - done);
        if (!read_at(o->f, ((uint64_t)sector + 1) * o->sector_size, buf + done, chunk)) {
            free(buf);
            return NULL;
        }
        done += chunk;
        sector = fat_next(o, sector);
    }
    return buf;
}

/* Read a stream below the mini-stream cutoff using the mini FAT. */
static unsigned char *read_mini_stream(const ole *o, uint32_t start, uint64_t size) {
    if (size == 0 || size > OLE_STREAM_MAX) return NULL;
    unsigned char *root = read_chain(o, o->root_start, o->root_size, OLE_ROOT_MAX);
    if (!root) return NULL;
    unsigned char *buf = malloc((size_t)size);
    if (!buf) {
        free(root);
        return NULL;
    }
    uint64_t done = 0;
    uint32_t sector = start;
    size_t guard = 0;
    while (done < size) {
        if ((size_t)sector >= o->minifat_count || guard++ > o->minifat_count) {
            free(buf);
            free(root);
            return NULL;
        }
        uint64_t off = (uint64_t)sector * o->mini_sector_size;
        size_t chunk = o->mini_sector_size;
        if ((uint64_t)chunk > size - done) chunk = (size_t)(size - done);
        if (off + chunk > o->root_size) {
            free(buf);
            free(root);
            return NULL;
        }
        memcpy(buf + done, root + off, chunk);
        done += chunk;
        sector = o->minifat[sector];
    }
    free(root);
    return buf;
}

static unsigned char *read_ole_stream(const ole *o, uint32_t start, uint64_t size) {
    if (size == 0 || size > OLE_STREAM_MAX) return NULL;
    if (size < o->cutoff) return read_mini_stream(o, start, size);
    return read_chain(o, start, size, OLE_STREAM_MAX);
}

static bool load_fat(ole *o, const unsigned char *header, uint64_t file_size) {
    uint32_t num_fat = rd32(header + 0x2C);
    uint32_t num_difat = rd32(header + 0x48);
    size_t per_sector = o->sector_size / 4;
    uint64_t total_sectors = file_size / o->sector_size;
    if (num_fat == 0 || num_fat > total_sectors || num_fat > 65536) return false;

    uint32_t *fat_sectors = calloc(num_fat, sizeof *fat_sectors);
    if (!fat_sectors) return false;
    size_t found = 0;
    for (int i = 0; i < 109 && found < num_fat; i++) {
        uint32_t s = rd32(header + 0x4C + (size_t)i * 4);
        if (s == OLE_FREESECT || s == OLE_ENDOFCHAIN) continue;
        if ((uint64_t)s < total_sectors) fat_sectors[found++] = s;
    }
    uint32_t difat_sector = rd32(header + 0x44);
    size_t guard = 0;
    while (found < num_fat && difat_sector != OLE_ENDOFCHAIN && difat_sector != OLE_FREESECT &&
           guard++ <= num_difat + 1 && (uint64_t)difat_sector < total_sectors) {
        unsigned char *sec = malloc(o->sector_size);
        if (!sec) break;
        if (!read_at(o->f, ((uint64_t)difat_sector + 1) * o->sector_size, sec, o->sector_size)) {
            free(sec);
            break;
        }
        for (size_t i = 0; i + 1 < per_sector && found < num_fat; i++) {
            uint32_t s = rd32(sec + i * 4);
            if (s == OLE_FREESECT || s == OLE_ENDOFCHAIN) continue;
            if ((uint64_t)s < total_sectors) fat_sectors[found++] = s;
        }
        difat_sector = rd32(sec + (per_sector - 1) * 4);
        free(sec);
    }
    if (found < num_fat) {
        free(fat_sectors);
        return false;
    }

    o->fat_count = (size_t)num_fat * per_sector;
    o->fat = malloc(o->fat_count * sizeof *o->fat);
    if (!o->fat) {
        free(fat_sectors);
        return false;
    }
    for (uint32_t i = 0; i < num_fat; i++) {
        unsigned char *sec = malloc(o->sector_size);
        if (!sec ||
            !read_at(o->f, ((uint64_t)fat_sectors[i] + 1) * o->sector_size, sec, o->sector_size)) {
            free(sec);
            free(fat_sectors);
            return false;
        }
        for (size_t j = 0; j < per_sector; j++) {
            o->fat[(size_t)i * per_sector + j] = rd32(sec + j * 4);
        }
        free(sec);
    }
    free(fat_sectors);
    return true;
}

static bool load_minifat(ole *o, const unsigned char *header) {
    uint32_t first = rd32(header + 0x3C);
    uint32_t count = rd32(header + 0x40);
    if (count == 0 || first == OLE_ENDOFCHAIN || first == OLE_FREESECT) return true;
    if (count > 65536) return false;
    size_t per_sector = o->sector_size / 4;
    o->minifat_count = (size_t)count * per_sector;
    o->minifat = malloc(o->minifat_count * sizeof *o->minifat);
    if (!o->minifat) return false;
    unsigned char *sec = malloc(o->sector_size);
    if (!sec) return false;
    uint32_t sector = first;
    for (uint32_t i = 0; i < count; i++) {
        if (!sector_ok(o, sector) ||
            !read_at(o->f, ((uint64_t)sector + 1) * o->sector_size, sec, o->sector_size)) {
            free(sec);
            return false;
        }
        for (size_t j = 0; j < per_sector; j++) {
            o->minifat[(size_t)i * per_sector + j] = rd32(sec + j * 4);
        }
        sector = fat_next(o, sector);
        if (sector == OLE_ENDOFCHAIN || sector == OLE_FREESECT) {
            for (uint32_t k = i + 1; k < count; k++) {
                memset(o->minifat + (size_t)k * per_sector, 0xFF, per_sector * sizeof(uint32_t));
            }
            break;
        }
    }
    free(sec);
    return true;
}

static bool load_directory(ole *o, const unsigned char *header) {
    uint32_t sector = rd32(header + 0x30);
    size_t cap = 4096;
    o->dir = malloc(cap);
    if (!o->dir) return false;
    o->dir_size = 0;
    size_t guard = 0;
    while (sector != OLE_ENDOFCHAIN && sector != OLE_FREESECT) {
        if (!sector_ok(o, sector) || guard++ > o->fat_count) return false;
        if (o->dir_size + o->sector_size > OLE_DIR_MAX) return false;
        if (o->dir_size + o->sector_size > cap) {
            size_t next = cap * 2;
            while (next < o->dir_size + o->sector_size) next *= 2;
            if (next > OLE_DIR_MAX) next = OLE_DIR_MAX;
            unsigned char *grown = realloc(o->dir, next);
            if (!grown) return false;
            o->dir = grown;
            cap = next;
        }
        if (!read_at(o->f, ((uint64_t)sector + 1) * o->sector_size,
                     o->dir + o->dir_size, o->sector_size)) {
            return false;
        }
        o->dir_size += o->sector_size;
        sector = fat_next(o, sector);
    }
    return o->dir_size > 0;
}

/* Compare a UTF-16LE directory entry name with an ASCII name. */
static bool dir_name_is(const unsigned char *entry, const char *ascii) {
    size_t len = rd16(entry + 0x40);
    if (len < 2 || len > 64) return false;
    size_t chars = len / 2 - 1; /* drop the terminating NUL */
    for (size_t i = 0; i < chars; i++) {
        uint16_t c = rd16(entry + i * 2);
        if (ascii[i] == '\0') return false;
        if (c != (unsigned char)ascii[i]) return false;
    }
    return ascii[chars] == '\0';
}

static void filetime_to_text(uint64_t ft, char *out, size_t cap) {
    out[0] = '\0';
    const uint64_t epoch = 116444736000000000ULL;
    if (ft < epoch) return;
    time_t t = (time_t)((ft - epoch) / 10000000ULL);
    struct tm *tm = gmtime(&t);
    if (!tm) return;
    strftime(out, cap, "%Y-%m-%dT%H:%M:%SZ", tm);
}

#ifdef _WIN32
static bool ansi_to_utf8(const unsigned char *src, size_t len, unsigned cp,
                         char *out, size_t cap) {
    if (!src || cap == 0) return false;
    out[0] = '\0';
    if (cp == 0 || cp == 65001) cp = CP_UTF8;
    if (cp > 65535) cp = CP_ACP;
    while (len > 0 && src[len - 1] == 0) len--;
    if (len == 0) return false;
    int wlen = MultiByteToWideChar(cp, 0, (const char *)src, (int)len, NULL, 0);
    if (wlen <= 0) return false;
    wchar_t *wide = malloc(((size_t)wlen + 1) * sizeof *wide);
    if (!wide) return false;
    MultiByteToWideChar(cp, 0, (const char *)src, (int)len, wide, wlen);
    int n = WideCharToMultiByte(CP_UTF8, 0, wide, wlen, out, (int)cap - 1, NULL, NULL);
    free(wide);
    if (n < 0) return false;
    out[n] = '\0';
    return true;
}

static bool utf16_to_utf8(const unsigned char *src, size_t chars, char *out, size_t cap) {
    if (!src || cap == 0) return false;
    out[0] = '\0';
    while (chars > 0 && rd16(src + (chars - 1) * 2) == 0) chars--;
    if (chars == 0) return false;
    wchar_t *wide = malloc((chars + 1) * sizeof *wide);
    if (!wide) return false;
    for (size_t i = 0; i < chars; i++) wide[i] = (wchar_t)rd16(src + i * 2);
    int n = WideCharToMultiByte(CP_UTF8, 0, wide, (int)chars, out, (int)cap - 1, NULL, NULL);
    free(wide);
    if (n < 0) return false;
    out[n] = '\0';
    return true;
}
#else
static bool ansi_to_utf8(const unsigned char *src, size_t len, unsigned cp,
                         char *out, size_t cap) {
    (void)cp;
    return mkt_meta_copy(out, cap, (const char *)src); /* ASCII fallback */
}
static bool utf16_to_utf8(const unsigned char *src, size_t chars, char *out, size_t cap) {
    size_t n = 0;
    out[0] = '\0';
    for (size_t i = 0; i < chars && n + 1 < cap; i++) {
        uint16_t c = rd16(src + i * 2);
        if (c == 0) break;
        out[n++] = c < 0x80 ? (char)c : '?';
    }
    out[n] = '\0';
    return n > 0;
}
#endif

typedef struct summary_values {
    unsigned codepage;
    char title[MKT_META_TITLE_CAP];
    char subject[1024];
    char author[1024];
    char keywords[1024];
    char comments[MKT_META_DESC_CAP];
    char last_saved_by[256];
    char app_name[256];
    char create_time[64];
    char save_time[64];
    int page_count;
} summary_values;

static void parse_section(const unsigned char *stream, size_t size, uint32_t section_off,
                          summary_values *v) {
    if (section_off + 8 > size) return;
    const unsigned char *sec = stream + section_off;
    size_t sec_size = rd32(sec);
    if ((size_t)section_off + sec_size > size) sec_size = size - section_off;
    if (sec_size < 8) return;
    uint32_t count = rd32(sec + 4);
    if (count > 4096) count = 4096;

    /* First pass: codepage property (id 1, VT_I2). */
    for (uint32_t i = 0; i < count; i++) {
        uint32_t id = rd32(sec + 8 + (size_t)i * 8);
        uint32_t off = rd32(sec + 8 + (size_t)i * 8 + 4);
        if (id != 1 || off + 6 > sec_size) continue;
        if (rd32(sec + off) == 2) v->codepage = (unsigned)rd16(sec + off + 4);
    }

    for (uint32_t i = 0; i < count; i++) {
        uint32_t id = rd32(sec + 8 + (size_t)i * 8);
        uint32_t off = rd32(sec + 8 + (size_t)i * 8 + 4);
        if (off + 8 > sec_size) continue;
        const unsigned char *p = sec + off;
        uint32_t type = rd32(p);
        char text[MKT_META_DESC_CAP];
        if (type == 0x1E) { /* VT_LPSTR */
            uint32_t len = rd32(p + 4);
            if (len == 0 || (uint64_t)off + 8 + len > sec_size) continue;
            if (!ansi_to_utf8(p + 8, len, v->codepage, text, sizeof text)) continue;
            mkt_meta_trim(text);
        } else if (type == 0x1F) { /* VT_LPWSTR */
            uint32_t chars = rd32(p + 4);
            if (chars == 0 || off + 8 + (uint64_t)chars * 2 > sec_size) continue;
            if (!utf16_to_utf8(p + 8, chars, text, sizeof text)) continue;
            mkt_meta_trim(text);
        } else if (type == 0x03 && off + 8 <= sec_size) { /* VT_I4 */
            uint32_t val = rd32(p + 4);
            if (id == 14) v->page_count = (int)val;
            continue;
        } else if (type == 0x40 && off + 12 <= sec_size) { /* VT_FILETIME */
            char stamp[64];
            filetime_to_text(rd64(p + 4), stamp, sizeof stamp);
            if (!stamp[0]) continue;
            if (id == 12) mkt_meta_copy(v->create_time, sizeof v->create_time, stamp);
            else if (id == 13) mkt_meta_copy(v->save_time, sizeof v->save_time, stamp);
            continue;
        } else {
            continue;
        }
        if (!text[0]) continue;
        switch (id) {
        case 2: mkt_meta_copy(v->title, sizeof v->title, text); break;
        case 3: mkt_meta_copy(v->subject, sizeof v->subject, text); break;
        case 4: mkt_meta_copy(v->author, sizeof v->author, text); break;
        case 5: mkt_meta_copy(v->keywords, sizeof v->keywords, text); break;
        case 6: mkt_meta_copy(v->comments, sizeof v->comments, text); break;
        case 8: mkt_meta_copy(v->last_saved_by, sizeof v->last_saved_by, text); break;
        case 18: mkt_meta_copy(v->app_name, sizeof v->app_name, text); break;
        default: break;
        }
    }
}

mkt_error mkt_meta_read_doc(const char *path, mkt_metadata *out) {
    ole o;
    memset(&o, 0, sizeof o);
    o.f = mkt_meta_fopen(path);
    if (!o.f) {
        mkt_meta_copy(out->error, sizeof out->error, "Cannot open DOC file.");
        return MKT_ERR_IO;
    }
    if (!seek64(o.f, 0)) {
        ole_free(&o);
        mkt_meta_copy(out->error, sizeof out->error, "Cannot read DOC file.");
        return MKT_ERR_IO;
    }
#ifdef _WIN32
    _fseeki64(o.f, 0, SEEK_END);
    __int64 end = _ftelli64(o.f);
    if (end < 512) {
#else
    fseek(o.f, 0, SEEK_END);
    long end = ftell(o.f);
    if (end < 512) {
#endif
        ole_free(&o);
        mkt_meta_copy(out->error, sizeof out->error, "Not a valid DOC file.");
        return MKT_ERR_IO;
    }
    unsigned char header[512];
    static const unsigned char sig[8] = { 0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1 };
    if (!read_at(o.f, 0, header, sizeof header) || memcmp(header, sig, 8) != 0) {
        ole_free(&o);
        mkt_meta_copy(out->error, sizeof out->error, "Not a valid DOC file.");
        return MKT_ERR_IO;
    }

    uint16_t shift = rd16(header + 0x1E);
    uint16_t mini_shift = rd16(header + 0x20);
    if ((shift != 9 && shift != 12) || mini_shift != 6) {
        ole_free(&o);
        mkt_meta_copy(out->error, sizeof out->error, "Unsupported DOC file layout.");
        return MKT_ERR_IO;
    }
    o.sector_size = 1u << shift;
    o.mini_sector_size = 1u << mini_shift;
    o.cutoff = rd32(header + 0x38);
    if (o.cutoff == 0) o.cutoff = 4096;

    bool ok = load_fat(&o, header, (uint64_t)end) &&
              load_directory(&o, header) &&
              load_minifat(&o, header);
    if (!ok) {
        ole_free(&o);
        mkt_meta_copy(out->error, sizeof out->error, "Corrupt DOC file.");
        return MKT_ERR_IO;
    }

    const unsigned char *summary = NULL;
    uint32_t summary_start = 0;
    uint64_t summary_size = 0;
    bool have_root = false;
    for (size_t off = 0; off + 128 <= o.dir_size; off += 128) {
        const unsigned char *e = o.dir + off;
        unsigned char type = e[0x42];
        if (type == 5 && !have_root) {
            have_root = true;
            o.root_start = rd32(e + 0x74);
            o.root_size = rd64(e + 0x78);
        } else if (type == 2 && dir_name_is(e, "\x05SummaryInformation")) {
            summary = e;
            summary_start = rd32(e + 0x74);
            summary_size = rd64(e + 0x78);
        }
    }

    if (!summary) {
        /* Valid compound file without summary metadata. Not an error. */
        ole_free(&o);
        return MKT_OK;
    }
    unsigned char *stream = read_ole_stream(&o, summary_start, summary_size);
    if (!stream || summary_size < 28) {
        free(stream);
        ole_free(&o);
        mkt_meta_copy(out->error, sizeof out->error, "DOC summary metadata cannot be read.");
        return MKT_ERR_IO;
    }

    summary_values v;
    memset(&v, 0, sizeof v);
    v.codepage = 1252;
    size_t size = (size_t)summary_size;
    uint16_t byte_order = rd16(stream);
    uint32_t num_sets = rd32(stream + 24);
    if (byte_order == 0xFFFE && num_sets > 0) {
        if (num_sets > 8) num_sets = 8;
        for (uint32_t i = 0; i < num_sets; i++) {
            size_t base = 28 + (size_t)i * 20;
            if (base + 20 > size) break;
            parse_section(stream, size, rd32(stream + base + 16), &v);
        }
    }
    free(stream);
    ole_free(&o);

    if (v.title[0]) mkt_meta_copy(out->title, sizeof out->title, v.title);
    if (v.author[0]) mkt_meta_add_authors_split(out, v.author);
    if (v.comments[0]) mkt_meta_copy(out->description, sizeof out->description, v.comments);
    else if (v.subject[0]) mkt_meta_copy(out->description, sizeof out->description, v.subject);

    if (out->title[0]) mkt_meta_raw_add(out, "title", out->title);
    if (v.author[0]) mkt_meta_raw_add(out, "author", v.author);
    if (v.subject[0]) mkt_meta_raw_add(out, "subject", v.subject);
    if (v.keywords[0]) mkt_meta_raw_add(out, "keywords", v.keywords);
    if (v.comments[0]) mkt_meta_raw_add(out, "comments", v.comments);
    if (v.last_saved_by[0]) mkt_meta_raw_add(out, "last_saved_by", v.last_saved_by);
    if (v.app_name[0]) mkt_meta_raw_add(out, "application", v.app_name);
    if (v.create_time[0]) mkt_meta_raw_add(out, "create_time", v.create_time);
    if (v.save_time[0]) mkt_meta_raw_add(out, "save_time", v.save_time);
    if (v.page_count > 0) {
        out->page_count = v.page_count;
        char buf[32];
        snprintf(buf, sizeof buf, "%d", v.page_count);
        mkt_meta_raw_add(out, "pages", buf);
    }
    return MKT_OK;
}
