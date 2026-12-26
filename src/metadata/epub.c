#include "metadata/metadata.h"

#include "metadata/meta_util.h"
#include "metadata/zip_util.h"

#include <expat.h>
#include <stdlib.h>
#include <string.h>

#define EPUB_CONTAINER_MAX (1u * 1024u * 1024u)
#define EPUB_OPF_MAX (4u * 1024u * 1024u)

static const char *local_name(const char *name) {
    const char *colon = strrchr(name, ':');
    return colon ? colon + 1 : name;
}

static void copy_lower(char *dst, size_t cap, const char *src) {
    size_t i = 0;
    for (; src[i] && i + 1 < cap; i++) {
        char c = src[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        dst[i] = c;
    }
    dst[i] = '\0';
}

/* ----- container.xml: find the OPF full-path ----- */

typedef struct container_state {
    char opf_path[512];
} container_state;

static void container_start(void *user, const XML_Char *name, const XML_Char **atts) {
    container_state *st = user;
    if (st->opf_path[0]) return;
    if (strcmp(local_name(name), "rootfile") != 0) return;
    for (int i = 0; atts && atts[i]; i += 2) {
        if (strcmp(local_name(atts[i]), "full-path") == 0) {
            mkt_meta_copy(st->opf_path, sizeof st->opf_path, atts[i + 1]);
            return;
        }
    }
}

/* ----- OPF metadata ----- */

typedef struct opf_state {
    mkt_metadata *m;
    char stack[32][48];
    int depth;
    char text[2048];
    size_t text_len;
    int meta_depth; /* -1 when outside <metadata> */
    char subjects[1024];
    char raw_date[64];
    char raw_creator[1024];
    int first_date_year;
    int spine_count;
} opf_state;

static void opf_start(void *user, const XML_Char *name, const XML_Char **atts) {
    (void)atts;
    opf_state *st = user;
    st->text_len = 0;
    st->text[0] = '\0';
    const char *local = local_name(name);
    if (strcmp(local, "itemref") == 0) st->spine_count++;
    if (st->meta_depth < 0 && strcmp(local, "metadata") == 0) st->meta_depth = st->depth;
    if (st->depth < 32) {
        copy_lower(st->stack[st->depth], sizeof st->stack[st->depth], local);
    }
    st->depth++;
}

static void opf_end(void *user, const XML_Char *name) {
    (void)name;
    opf_state *st = user;
    st->depth--;
    bool inside = st->meta_depth >= 0 && st->depth > st->meta_depth &&
                  st->depth < 32;
    if (st->depth == st->meta_depth) st->meta_depth = -1;
    if (!inside) return;

    const char *local = st->stack[st->depth];
    st->text[st->text_len] = '\0';
    mkt_meta_trim(st->text);
    if (!st->text[0]) return;

    mkt_metadata *m = st->m;
    if (strcmp(local, "title") == 0) {
        if (!m->title[0]) mkt_meta_copy(m->title, sizeof m->title, st->text);
    } else if (strcmp(local, "creator") == 0) {
        mkt_meta_add_author(m, st->text);
        mkt_meta_append(st->raw_creator, sizeof st->raw_creator, st->text, "; ");
    } else if (strcmp(local, "publisher") == 0) {
        if (!m->publisher[0]) mkt_meta_copy(m->publisher, sizeof m->publisher, st->text);
    } else if (strcmp(local, "date") == 0) {
        if (!st->raw_date[0]) mkt_meta_copy(st->raw_date, sizeof st->raw_date, st->text);
        if (!st->first_date_year) st->first_date_year = mkt_meta_year_from_date(st->text);
    } else if (strcmp(local, "language") == 0) {
        if (!m->language[0]) mkt_meta_copy(m->language, sizeof m->language, st->text);
    } else if (strcmp(local, "identifier") == 0) {
        mkt_meta_append(m->identifiers, sizeof m->identifiers, st->text, "; ");
    } else if (strcmp(local, "description") == 0) {
        if (!m->description[0]) mkt_meta_copy(m->description, sizeof m->description, st->text);
    } else if (strcmp(local, "subject") == 0) {
        mkt_meta_append(st->subjects, sizeof st->subjects, st->text, "; ");
    }
}

static void opf_text(void *user, const XML_Char *s, int len) {
    opf_state *st = user;
    if (st->meta_depth < 0 || st->depth <= st->meta_depth || len <= 0) return;
    size_t room = sizeof st->text - 1 - st->text_len;
    if (room == 0) return;
    size_t n = (size_t)len < room ? (size_t)len : room;
    memcpy(st->text + st->text_len, s, n);
    st->text_len += n;
}

static bool parse_xml(unsigned char *buf, size_t size, void *user,
                      XML_StartElementHandler start, XML_EndElementHandler end,
                      XML_CharacterDataHandler text) {
    XML_Parser parser = XML_ParserCreate(NULL);
    if (!parser) return false;
    XML_SetUserData(parser, user);
    XML_SetElementHandler(parser, start, end);
    if (text) XML_SetCharacterDataHandler(parser, text);
    bool ok = XML_Parse(parser, (const char *)buf, (int)size, 1) == XML_STATUS_OK;
    XML_ParserFree(parser);
    return ok;
}

mkt_error mkt_meta_read_epub(const char *path, mkt_metadata *out) {
    unsigned char *container = NULL;
    size_t container_size = 0;
    if (!mkt_zip_extract(path, "META-INF/container.xml", EPUB_CONTAINER_MAX,
                         &container, &container_size)) {
        if (mkt_zip_has_entry(path, "META-INF/encryption.xml")) {
            out->encrypted = true;
            mkt_meta_copy(out->error, sizeof out->error, "File is encrypted or DRM protected.");
        } else {
            mkt_meta_copy(out->error, sizeof out->error, "Not a valid EPUB file.");
        }
        return MKT_ERR_IO;
    }

    container_state cs;
    memset(&cs, 0, sizeof cs);
    bool ok = parse_xml(container, container_size, &cs, container_start, NULL, NULL);
    free(container);
    if (!ok) {
        mkt_meta_copy(out->error, sizeof out->error, "Malformed container XML in EPUB.");
        return MKT_ERR_IO;
    }
    if (!cs.opf_path[0]) {
        mkt_meta_copy(out->error, sizeof out->error, "EPUB package document not found.");
        return MKT_ERR_IO;
    }

    unsigned char *opf = NULL;
    size_t opf_size = 0;
    if (!mkt_zip_extract(path, cs.opf_path, EPUB_OPF_MAX, &opf, &opf_size)) {
        mkt_meta_copy(out->error, sizeof out->error, "EPUB package document cannot be read.");
        return MKT_ERR_IO;
    }

    opf_state os;
    memset(&os, 0, sizeof os);
    os.m = out;
    os.meta_depth = -1;
    ok = parse_xml(opf, opf_size, &os, opf_start, opf_end, opf_text);
    free(opf);
    if (!ok) {
        mkt_meta_copy(out->error, sizeof out->error, "Malformed package XML in EPUB.");
        return MKT_ERR_IO;
    }

    if (!out->description[0] && os.subjects[0]) {
        mkt_meta_copy(out->description, sizeof out->description, os.subjects);
    }
    if (os.raw_date[0]) {
        mkt_meta_copy(out->pub_date, sizeof out->pub_date, os.raw_date);
        out->pub_year = mkt_meta_year_from_date(os.raw_date);
        if (!out->pub_year) out->pub_year = os.first_date_year;
    }

    /* Raw extracted values. */
    if (out->title[0]) mkt_meta_raw_add(out, "title", out->title);
    if (os.raw_creator[0]) mkt_meta_raw_add(out, "creator", os.raw_creator);
    if (out->publisher[0]) mkt_meta_raw_add(out, "publisher", out->publisher);
    if (os.raw_date[0]) mkt_meta_raw_add(out, "date", os.raw_date);
    if (out->language[0]) mkt_meta_raw_add(out, "language", out->language);
    if (out->identifiers[0]) mkt_meta_raw_add(out, "identifier", out->identifiers);
    if (out->description[0]) mkt_meta_raw_add(out, "description", out->description);
    if (os.subjects[0]) mkt_meta_raw_add(out, "subject", os.subjects);
    if (os.spine_count > 0) {
        out->page_count = os.spine_count;
        char buf[32];
        snprintf(buf, sizeof buf, "%d", os.spine_count);
        mkt_meta_raw_add(out, "pages", buf);
    }
    return MKT_OK;
}
