#include "metadata/cover.h"

#include "metadata/image_util.h"
#include "metadata/meta_util.h"
#include "metadata/zip_util.h"

#include <expat.h>
#include <pdfio.h>
#include <zlib.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COVER_EPUB_XML_MAX (4u * 1024u * 1024u)
#define COVER_EPUB_MAX_ITEMS 256
#define COVER_PDF_MAX_PIXELS 40000000u
#define COVER_PDF_MAX_STREAM (16u * 1024u * 1024u)

void mkt_cover_image_free(mkt_cover_image *img) {
    if (!img) return;
    free(img->data);
    memset(img, 0, sizeof *img);
}

bool mkt_cover_adopt(mkt_cover_image *out, unsigned char *data, size_t size) {
    if (!out || !data || size == 0) {
        free(data);
        return false;
    }
    char ext[8] = "";
    int w = 0, h = 0;
    if (!mkt_image_identify(data, size, ext, sizeof ext, &w, &h)) {
        free(data);
        return false;
    }
    mkt_cover_image_free(out);
    out->data = data;
    out->size = size;
    out->width = w;
    out->height = h;
    snprintf(out->ext, sizeof out->ext, "%s", ext);
    return true;
}

/* ------------------------------------------------------------------------ */
/* EPUB                                                                      */
/* ------------------------------------------------------------------------ */

static const char *local_name(const char *name) {
    const char *colon = strrchr(name, ':');
    return colon ? colon + 1 : name;
}

static bool ascii_ieq(const char *a, const char *b) {
    for (;; a++, b++) {
        unsigned char ca = (unsigned char)*a;
        unsigned char cb = (unsigned char)*b;
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
        if (ca != cb) return false;
        if (ca == 0) return true;
    }
}

static bool has_token_ci(const char *list, const char *token) {
    if (!list || !token) return false;
    size_t tlen = strlen(token);
    const char *p = list;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
        const char *start = p;
        while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') p++;
        if ((size_t)(p - start) == tlen) {
            bool same = true;
            for (size_t i = 0; i < tlen; i++) {
                unsigned char ca = (unsigned char)start[i];
                unsigned char cb = (unsigned char)token[i];
                if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
                if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
                if (ca != cb) { same = false; break; }
            }
            if (same) return true;
        }
    }
    return false;
}

typedef struct epub_container {
    char opf_path[512];
} epub_container;

static void xml_noop_end(void *user, const XML_Char *name) {
    (void)user; (void)name;
}

static void container_start(void *user, const XML_Char *name, const XML_Char **atts) {
    epub_container *st = user;
    if (st->opf_path[0]) return;
    if (strcmp(local_name(name), "rootfile") != 0) return;
    for (int i = 0; atts && atts[i]; i += 2) {
        if (strcmp(local_name(atts[i]), "full-path") == 0) {
            mkt_meta_copy(st->opf_path, sizeof st->opf_path, atts[i + 1]);
            return;
        }
    }
}

typedef struct epub_cover_item {
    char id[128];
    char href[1024];
    char media_type[128];
    char properties[256];
} epub_cover_item;

typedef struct epub_opf {
    epub_cover_item items[COVER_EPUB_MAX_ITEMS];
    size_t item_count;
    char cover_meta_id[128];
} epub_opf;

static void opf_start(void *user, const XML_Char *name, const XML_Char **atts) {
    epub_opf *st = user;
    const char *local = local_name(name);
    if (strcmp(local, "item") == 0) {
        if (st->item_count >= COVER_EPUB_MAX_ITEMS) return;
        epub_cover_item *item = &st->items[st->item_count];
        memset(item, 0, sizeof *item);
        for (int i = 0; atts && atts[i]; i += 2) {
            const char *key = local_name(atts[i]);
            if (strcmp(key, "id") == 0) mkt_meta_copy(item->id, sizeof item->id, atts[i + 1]);
            else if (strcmp(key, "href") == 0) mkt_meta_copy(item->href, sizeof item->href, atts[i + 1]);
            else if (strcmp(key, "media-type") == 0)
                mkt_meta_copy(item->media_type, sizeof item->media_type, atts[i + 1]);
            else if (strcmp(key, "properties") == 0)
                mkt_meta_copy(item->properties, sizeof item->properties, atts[i + 1]);
        }
        if (item->href[0]) st->item_count++;
    } else if (strcmp(local, "meta") == 0) {
        const char *name_val = NULL;
        const char *content = NULL;
        for (int i = 0; atts && atts[i]; i += 2) {
            const char *key = local_name(atts[i]);
            if (strcmp(key, "name") == 0) name_val = atts[i + 1];
            else if (strcmp(key, "content") == 0) content = atts[i + 1];
        }
        if (name_val && content && ascii_ieq(name_val, "cover")) {
            mkt_meta_copy(st->cover_meta_id, sizeof st->cover_meta_id, content);
        }
    }
}

static bool parse_epub_xml(unsigned char *buf, size_t size, void *user,
                           XML_StartElementHandler start, XML_EndElementHandler end) {
    XML_Parser parser = XML_ParserCreate(NULL);
    if (!parser) return false;
    XML_SetUserData(parser, user);
    XML_SetElementHandler(parser, start, end);
    bool ok = XML_Parse(parser, (const char *)buf, (int)size, 1) == XML_STATUS_OK;
    XML_ParserFree(parser);
    return ok;
}

static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Resolve an OPF-relative href to a ZIP entry path. Rejects paths that climb
 * above the archive root. */
static bool resolve_epub_path(const char *opf_path, const char *href, char *out, size_t cap) {
    if (!opf_path || !href || !href[0] || !out || cap == 0) return false;
    char decoded[1024];
    size_t d = 0;
    for (size_t i = 0; href[i] && d + 1 < sizeof decoded; i++) {
        if (href[i] == '#' || href[i] == '?') break;
        if (href[i] == '%' && hex_value(href[i + 1]) >= 0 && hex_value(href[i + 2]) >= 0) {
            decoded[d++] = (char)(hex_value(href[i + 1]) * 16 + hex_value(href[i + 2]));
            i += 2;
        } else {
            decoded[d++] = href[i] == '\\' ? '/' : href[i];
        }
    }
    decoded[d] = '\0';
    if (!decoded[0]) return false;

    char joined[1400];
    if (decoded[0] == '/') {
        snprintf(joined, sizeof joined, "%s", decoded + 1);
    } else {
        const char *slash = strrchr(opf_path, '/');
        if (slash) {
            size_t dir_len = (size_t)(slash - opf_path) + 1;
            if (dir_len + strlen(decoded) + 1 > sizeof joined) return false;
            memcpy(joined, opf_path, dir_len);
            memcpy(joined + dir_len, decoded, strlen(decoded) + 1);
        } else {
            snprintf(joined, sizeof joined, "%s", decoded);
        }
    }

    const char *segs[128];
    size_t seg_len[128];
    size_t seg_count = 0;
    const char *p = joined;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        const char *start = p;
        while (*p && *p != '/') p++;
        size_t len = (size_t)(p - start);
        if (len == 1 && start[0] == '.') continue;
        if (len == 2 && start[0] == '.' && start[1] == '.') {
            if (seg_count == 0) return false;
            seg_count--;
            continue;
        }
        if (seg_count >= 128) return false;
        segs[seg_count] = start;
        seg_len[seg_count] = len;
        seg_count++;
    }
    if (seg_count == 0) return false;
    size_t pos = 0;
    for (size_t i = 0; i < seg_count; i++) {
        if (i > 0) {
            if (pos + 1 >= cap) return false;
            out[pos++] = '/';
        }
        if (pos + seg_len[i] >= cap) return false;
        memcpy(out + pos, segs[i], seg_len[i]);
        pos += seg_len[i];
    }
    out[pos] = '\0';
    return true;
}

mkt_error mkt_cover_read_epub(const char *path, mkt_cover_image *out) {
    unsigned char *container = NULL;
    size_t container_size = 0;
    if (!mkt_zip_extract(path, "META-INF/container.xml", COVER_EPUB_XML_MAX,
                         &container, &container_size)) {
        return MKT_ERR_IO;
    }

    epub_container cs;
    memset(&cs, 0, sizeof cs);
    bool ok = parse_epub_xml(container, container_size, &cs, container_start, xml_noop_end);
    free(container);
    if (!ok || !cs.opf_path[0]) return MKT_ERR_IO;

    unsigned char *opf = NULL;
    size_t opf_size = 0;
    if (!mkt_zip_extract(path, cs.opf_path, COVER_EPUB_XML_MAX, &opf, &opf_size)) {
        return MKT_ERR_IO;
    }

    epub_opf parsed;
    memset(&parsed, 0, sizeof parsed);
    ok = parse_epub_xml(opf, opf_size, &parsed, opf_start, xml_noop_end);
    free(opf);
    if (!ok) return MKT_ERR_IO;

    const epub_cover_item *chosen = NULL;
    for (size_t i = 0; i < parsed.item_count; i++) {
        if (has_token_ci(parsed.items[i].properties, "cover-image")) {
            chosen = &parsed.items[i];
            break;
        }
    }
    if (!chosen && parsed.cover_meta_id[0]) {
        for (size_t i = 0; i < parsed.item_count; i++) {
            if (strcmp(parsed.items[i].id, parsed.cover_meta_id) == 0) {
                chosen = &parsed.items[i];
                break;
            }
        }
    }
    if (!chosen) return MKT_ERR_UNSUPPORTED;

    char entry[1024];
    if (!resolve_epub_path(cs.opf_path, chosen->href, entry, sizeof entry)) {
        return MKT_ERR_IO;
    }
    unsigned char *data = NULL;
    size_t size = 0;
    if (!mkt_zip_extract(path, entry, MKT_COVER_MAX_BYTES, &data, &size)) {
        return MKT_ERR_IO;
    }
    if (!mkt_cover_adopt(out, data, size)) return MKT_ERR_IO;
    return MKT_OK;
}

/* ------------------------------------------------------------------------ */
/* DOCX                                                                      */
/* ------------------------------------------------------------------------ */

mkt_error mkt_cover_read_docx(const char *path, mkt_cover_image *out) {
    static const char *const candidates[] = {
        "docProps/thumbnail.jpeg",
        "docProps/thumbnail.jpg"
    };
    for (size_t i = 0; i < sizeof candidates / sizeof candidates[0]; i++) {
        unsigned char *data = NULL;
        size_t size = 0;
        if (!mkt_zip_extract(path, candidates[i], MKT_COVER_MAX_BYTES, &data, &size)) continue;
        if (mkt_cover_adopt(out, data, size)) return MKT_OK;
    }
    return MKT_ERR_UNSUPPORTED;
}

/* ------------------------------------------------------------------------ */
/* PDF                                                                       */
/* ------------------------------------------------------------------------ */

static bool pdf_quiet_error(pdfio_file_t *pdf, const char *message, void *data) {
    (void)pdf; (void)message; (void)data;
    return true;
}

static bool pdf_read_raw_stream(pdfio_stream_t *st, size_t max,
                                unsigned char **out, size_t *out_size) {
    unsigned char *buf = NULL;
    size_t size = 0, cap = 0;
    unsigned char chunk[16384];
    for (;;) {
        ssize_t n = pdfioStreamRead(st, chunk, sizeof chunk);
        if (n < 0) break;
        if (n == 0) break;
        size_t need = size + (size_t)n;
        if (need > max) break;
        if (need > cap) {
            size_t next = cap ? cap * 2 : 65536;
            while (next < need) next *= 2;
            if (next > max + 1) next = max + 1;
            unsigned char *grown = realloc(buf, next);
            if (!grown) {
                free(buf);
                return false;
            }
            buf = grown;
            cap = next;
        }
        memcpy(buf + size, chunk, (size_t)n);
        size = need;
    }
    if (!buf || size == 0 || size > max) {
        free(buf);
        return false;
    }
    *out = buf;
    *out_size = size;
    return true;
}

static void png_predictor_byte(unsigned char *rows, size_t rowbytes, size_t y,
                               int filter, size_t x, size_t bpp) {
    unsigned char *row = rows + y * rowbytes;
    const unsigned char *prev = y > 0 ? rows + (y - 1) * rowbytes : NULL;
    unsigned char left = x >= bpp ? row[x - bpp] : 0;
    unsigned char up = prev ? prev[x] : 0;
    unsigned char upleft = (prev && x >= bpp) ? prev[x - bpp] : 0;
    switch (filter) {
    case 0: break;
    case 1: row[x] = (unsigned char)(row[x] + left); break;
    case 2: row[x] = (unsigned char)(row[x] + up); break;
    case 3: row[x] = (unsigned char)(row[x] + ((left + up) >> 1)); break;
    case 4: {
        int p = (int)left + (int)up - (int)upleft;
        int pa = p > left ? p - left : left - p;
        int pb = p > up ? p - up : up - p;
        int pc = p > upleft ? p - upleft : upleft - p;
        unsigned char pred = (pa <= pb && pa <= pc) ? left : (pb <= pc ? up : upleft);
        row[x] = (unsigned char)(row[x] + pred);
        break;
    }
    default: break;
    }
}

/* Undo a PNG predictor. In place, in_data has h rows of (1 + rowbytes). */
static bool pdf_undo_png_predictor(const unsigned char *in, size_t in_size, size_t rowbytes,
                                   size_t rows, size_t bpp, unsigned char **out) {
    size_t need = (rowbytes + 1) * rows;
    if (in_size < need) return false;
    unsigned char *dst = malloc(rows * rowbytes);
    if (!dst) return false;
    for (size_t y = 0; y < rows; y++) {
        const unsigned char *src = in + y * (rowbytes + 1);
        int filter = src[0];
        if (filter < 0 || filter > 4) {
            free(dst);
            return false;
        }
        memcpy(dst + y * rowbytes, src + 1, rowbytes);
        for (size_t x = 0; x < rowbytes; x++) {
            png_predictor_byte(dst, rowbytes, y, filter, x, bpp);
        }
    }
    *out = dst;
    return true;
}

static bool pdf_inflate_image(const unsigned char *raw, size_t raw_size,
                              int w, int h, int colors, int predictor,
                              unsigned char **samples, size_t *samples_size) {
    size_t rowbytes = (size_t)w * (size_t)colors;
    size_t rows = (size_t)h;
    if (rowbytes == 0 || rows == 0 || rowbytes > COVER_PDF_MAX_PIXELS) return false;
    bool png_pred = predictor >= 10 && predictor <= 15;
    size_t expected = png_pred ? (rowbytes + 1) * rows : rowbytes * rows;
    if (expected == 0 || expected > COVER_PDF_MAX_STREAM * 4u) return false;

    unsigned char *inflated = malloc(expected);
    if (!inflated) return false;
    uLongf dest_len = (uLongf)expected;
    int zrc = uncompress(inflated, &dest_len, raw, (uLong)raw_size);
    if (zrc != Z_OK || dest_len != (uLongf)expected) {
        /* Some encoders pad the original row length. Retry with a larger
         * buffer and use what was decoded. */
        free(inflated);
        size_t bigger = expected * 2;
        if (bigger > COVER_PDF_MAX_STREAM * 4u) return false;
        inflated = malloc(bigger);
        if (!inflated) return false;
        dest_len = (uLongf)bigger;
        zrc = uncompress(inflated, &dest_len, raw, (uLong)raw_size);
        if (zrc != Z_OK || dest_len < expected) {
            free(inflated);
            return false;
        }
        dest_len = (uLongf)expected;
    }

    if (png_pred) {
        unsigned char *rows_out = NULL;
        if (!pdf_undo_png_predictor(inflated, (size_t)dest_len, rowbytes, rows,
                                    (size_t)colors, &rows_out)) {
            free(inflated);
            return false;
        }
        free(inflated);
        *samples = rows_out;
        *samples_size = rowbytes * rows;
        return true;
    }
    if (predictor == 2) {
        for (size_t y = 1; y < rows; y++) {
            unsigned char *row = inflated + y * rowbytes;
            const unsigned char *prev = inflated + (y - 1) * rowbytes;
            for (size_t x = 0; x < rowbytes; x++) {
                row[x] = (unsigned char)(row[x] + prev[x]);
            }
        }
    }
    *samples = inflated;
    *samples_size = rowbytes * rows;
    return true;
}

static bool pdf_extract_image_obj(pdfio_obj_t *obj, mkt_cover_image *out) {
    if (!obj) return false;
    const char *subtype = pdfioObjGetSubtype(obj);
    if (!subtype || strcmp(subtype, "Image") != 0) return false;
    pdfio_dict_t *dict = pdfioObjGetDict(obj);
    if (!dict) return false;

    const char *filter = pdfioDictGetName(dict, "Filter");
    if (!filter) {
        pdfio_array_t *fa = pdfioDictGetArray(dict, "Filter");
        if (fa && pdfioArrayGetSize(fa) == 1) filter = pdfioArrayGetName(fa, 0);
        else if (fa) return false;
    }

    if (filter && strcmp(filter, "DCTDecode") == 0) {
        pdfio_stream_t *st = pdfioObjOpenStream(obj, false);
        if (!st) return false;
        unsigned char *data = NULL;
        size_t size = 0;
        bool ok = pdf_read_raw_stream(st, MKT_COVER_MAX_BYTES, &data, &size);
        pdfioStreamClose(st);
        if (!ok) return false;
        return mkt_cover_adopt(out, data, size);
    }

    if (filter && strcmp(filter, "FlateDecode") != 0) return false;

    int w = (int)pdfioDictGetNumber(dict, "Width");
    int h = (int)pdfioDictGetNumber(dict, "Height");
    int bpc = (int)pdfioDictGetNumber(dict, "BitsPerComponent");
    if (bpc == 0) bpc = 8;
    if (w < 1 || h < 1 || w > 10000 || h > 10000 || bpc != 8) return false;
    if ((unsigned long long)w * (unsigned long long)h > COVER_PDF_MAX_PIXELS) return false;

    const char *color_space = pdfioDictGetName(dict, "ColorSpace");
    int colors = 0;
    if (color_space && strcmp(color_space, "DeviceRGB") == 0) colors = 3;
    else if (color_space && strcmp(color_space, "DeviceGray") == 0) colors = 1;
    else return false;

    int predictor = 1;
    pdfio_dict_t *parms = pdfioDictGetDict(dict, "DecodeParms");
    if (parms) {
        int p = (int)pdfioDictGetNumber(parms, "Predictor");
        if (p > 1) predictor = p;
    }

    pdfio_stream_t *st = pdfioObjOpenStream(obj, false);
    if (!st) return false;
    unsigned char *raw = NULL;
    size_t raw_size = 0;
    bool read_ok = pdf_read_raw_stream(st, COVER_PDF_MAX_STREAM, &raw, &raw_size);
    pdfioStreamClose(st);
    if (!read_ok) return false;

    unsigned char *samples = NULL;
    size_t samples_size = 0;
    bool inflated = false;
    if (filter && strcmp(filter, "FlateDecode") == 0) {
        inflated = pdf_inflate_image(raw, raw_size, w, h, colors, predictor,
                                     &samples, &samples_size);
    } else {
        size_t need = (size_t)w * (size_t)colors * (size_t)h;
        if (raw_size >= need) {
            samples = malloc(need);
            if (samples) {
                memcpy(samples, raw, need);
                samples_size = need;
                inflated = true;
            }
        }
    }
    free(raw);
    if (!inflated) return false;

    size_t pixel_count = (size_t)w * (size_t)h;
    unsigned char *rgb = malloc(pixel_count * 3);
    if (!rgb) {
        free(samples);
        return false;
    }
    if (colors == 3) {
        memcpy(rgb, samples, pixel_count * 3);
    } else {
        for (size_t i = 0; i < pixel_count; i++) {
            rgb[i * 3] = samples[i];
            rgb[i * 3 + 1] = samples[i];
            rgb[i * 3 + 2] = samples[i];
        }
    }
    free(samples);

    unsigned char *png = NULL;
    size_t png_size = 0;
    bool encoded = mkt_image_encode_png(rgb, w, h, &png, &png_size);
    free(rgb);
    if (!encoded) return false;
    return mkt_cover_adopt(out, png, png_size);
}

typedef struct pdf_image_search {
    mkt_cover_image *out;
    bool found;
} pdf_image_search;

static bool pdf_xobject_cb(pdfio_dict_t *dict, const char *key, void *cb_data) {
    pdf_image_search *search = cb_data;
    if (search->found) return false;
    pdfio_obj_t *obj = pdfioDictGetObj(dict, key);
    if (!obj) return true;
    if (pdf_extract_image_obj(obj, search->out)) {
        search->found = true;
        return false;
    }
    return true;
}

mkt_error mkt_cover_read_pdf(const char *path, mkt_cover_image *out) {
    char narrow[1400];
    wchar_t temp_path[1400];
    if (!mkt_meta_pdf_path(path, narrow, sizeof narrow, temp_path,
                           sizeof temp_path / sizeof temp_path[0])) {
        return MKT_ERR_IO;
    }
    pdfio_file_t *pdf = pdfioFileOpen(narrow, NULL, NULL, pdf_quiet_error, NULL);
    if (!pdf) {
        mkt_meta_pdf_path_done(temp_path);
        return MKT_ERR_IO;
    }
    pdfio_encryption_t encryption = PDFIO_ENCRYPTION_NONE;
    pdfioFileGetPermissions(pdf, &encryption);
    if (encryption != PDFIO_ENCRYPTION_NONE) {
        pdfioFileClose(pdf);
        mkt_meta_pdf_path_done(temp_path);
        return MKT_ERR_UNSUPPORTED;
    }

    mkt_error result = MKT_ERR_UNSUPPORTED;
    pdfio_obj_t *page = pdfioFileGetPage(pdf, 0);
    if (page) {
        pdfio_dict_t *page_dict = pdfioObjGetDict(page);
        if (page_dict) {
            pdfio_obj_t *thumb = pdfioDictGetObj(page_dict, "Thumb");
            if (thumb && pdf_extract_image_obj(thumb, out)) {
                result = MKT_OK;
            } else {
                pdfio_dict_t *res = pdfioDictGetDict(page_dict, "Resources");
                pdfio_dict_t *xobj = res ? pdfioDictGetDict(res, "XObject") : NULL;
                if (xobj) {
                    pdf_image_search search;
                    search.out = out;
                    search.found = false;
                    pdfioDictIterateKeys(xobj, pdf_xobject_cb, &search);
                    if (search.found) result = MKT_OK;
                }
            }
        }
    }
    pdfioFileClose(pdf);
    mkt_meta_pdf_path_done(temp_path);
    return result;
}

/* ------------------------------------------------------------------------ */
/* Dispatch                                                                  */
/* ------------------------------------------------------------------------ */

mkt_error mkt_cover_extract(const char *path, const char *format, mkt_cover_image *out) {
    if (!out) return MKT_ERR_IO;
    memset(out, 0, sizeof *out);
    if (!path || !path[0] || !format) return MKT_ERR_PATH;

    if (strcmp(format, "pdf") == 0) return mkt_cover_read_pdf(path, out);
    if (strcmp(format, "epub") == 0) return mkt_cover_read_epub(path, out);
    if (strcmp(format, "docx") == 0) return mkt_cover_read_docx(path, out);
    if (strcmp(format, "doc") == 0) return MKT_ERR_UNSUPPORTED;
    return MKT_ERR_UNSUPPORTED;
}
