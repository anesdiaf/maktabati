#include "metadata/metadata.h"

#include "metadata/meta_util.h"
#include "metadata/zip_util.h"

#include <expat.h>
#include <stdlib.h>
#include <string.h>

#define DOCX_XML_MAX (4u * 1024u * 1024u)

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

typedef struct docx_state {
    mkt_metadata *m;
    char stack[24][48];
    int depth;
    char text[2048];
    size_t text_len;
    bool too_deep;
    char app_application[256];
    char app_company[256];
    char app_pages[32];
} docx_state;

static void docx_start(void *user, const XML_Char *name, const XML_Char **atts) {
    (void)atts;
    docx_state *st = user;
    st->text_len = 0;
    st->text[0] = '\0';
    if (st->depth < 24) {
        copy_lower(st->stack[st->depth], sizeof st->stack[st->depth], local_name(name));
    }
    st->depth++;
    st->too_deep = st->depth > 24;
}

static void docx_end(void *user, const XML_Char *name) {
    (void)name;
    docx_state *st = user;
    st->depth--;
    if (st->too_deep) {
        st->too_deep = false;
        return;
    }
    if (st->depth < 0 || st->depth >= 24) return;
    const char *local = st->stack[st->depth];
    st->text[st->text_len] = '\0';
    mkt_meta_trim(st->text);
    if (!st->text[0]) return;

    mkt_metadata *m = st->m;
    if (strcmp(local, "title") == 0) {
        if (!m->title[0]) mkt_meta_copy(m->title, sizeof m->title, st->text);
    } else if (strcmp(local, "creator") == 0) {
        mkt_meta_add_author(m, st->text);
    } else if (strcmp(local, "subject") == 0) {
        mkt_meta_raw_add(m, "subject", st->text);
        if (!m->description[0]) mkt_meta_copy(m->description, sizeof m->description, st->text);
    } else if (strcmp(local, "description") == 0) {
        mkt_meta_copy(m->description, sizeof m->description, st->text);
    } else if (strcmp(local, "language") == 0) {
        if (!m->language[0]) mkt_meta_copy(m->language, sizeof m->language, st->text);
    } else if (strcmp(local, "identifier") == 0) {
        mkt_meta_append(m->identifiers, sizeof m->identifiers, st->text, "; ");
        mkt_meta_raw_add(m, "identifier", st->text);
    } else if (strcmp(local, "keywords") == 0) {
        mkt_meta_raw_add(m, "keywords", st->text);
    } else if (strcmp(local, "created") == 0 || strcmp(local, "modified") == 0) {
        if (!m->pub_date[0] && strcmp(local, "created") == 0) {
            mkt_meta_copy(m->pub_date, sizeof m->pub_date, st->text);
        }
        mkt_meta_raw_add(m, local, st->text);
    } else if (strcmp(local, "application") == 0) {
        mkt_meta_copy(st->app_application, sizeof st->app_application, st->text);
    } else if (strcmp(local, "company") == 0) {
        mkt_meta_copy(st->app_company, sizeof st->app_company, st->text);
    } else if (strcmp(local, "pages") == 0) {
        mkt_meta_copy(st->app_pages, sizeof st->app_pages, st->text);
    }
}

static void docx_text(void *user, const XML_Char *s, int len) {
    docx_state *st = user;
    if (st->too_deep || len <= 0) return;
    size_t room = sizeof st->text - 1 - st->text_len;
    if (room == 0) return;
    size_t n = (size_t)len < room ? (size_t)len : room;
    memcpy(st->text + st->text_len, s, n);
    st->text_len += n;
}

static bool parse_xml(unsigned char *buf, size_t size, docx_state *st) {
    XML_Parser parser = XML_ParserCreate(NULL);
    if (!parser) return false;
    XML_SetUserData(parser, st);
    XML_SetElementHandler(parser, docx_start, docx_end);
    XML_SetCharacterDataHandler(parser, docx_text);
    bool ok = XML_Parse(parser, (const char *)buf, (int)size, 1) == XML_STATUS_OK;
    XML_ParserFree(parser);
    return ok;
}

mkt_error mkt_meta_read_docx(const char *path, mkt_metadata *out) {
    docx_state st;
    memset(&st, 0, sizeof st);
    st.m = out;

    unsigned char *core = NULL;
    size_t core_size = 0;
    bool has_core = mkt_zip_extract(path, "docProps/core.xml", DOCX_XML_MAX, &core, &core_size);
    unsigned char *app = NULL;
    size_t app_size = 0;
    bool has_app = mkt_zip_extract(path, "docProps/app.xml", DOCX_XML_MAX, &app, &app_size);

    if (!has_core && !has_app) {
        /* Encrypted OOXML is stored as an OLE2 compound file, not a ZIP. */
        static const unsigned char ole_sig[8] = { 0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1 };
        bool ole = false;
        FILE *head_file = mkt_meta_fopen(path);
        if (head_file) {
            unsigned char head[8];
            size_t got = fread(head, 1, sizeof head, head_file);
            fclose(head_file);
            ole = got == sizeof head && memcmp(head, ole_sig, 8) == 0;
        }
        if (ole) {
            out->encrypted = true;
            mkt_meta_copy(out->error, sizeof out->error, "File is encrypted or password protected.");
        } else {
            mkt_meta_copy(out->error, sizeof out->error, "Not a valid DOCX file.");
        }
        free(core);
        free(app);
        return MKT_ERR_IO;
    }

    bool ok = true;
    if (has_core) {
        if (!parse_xml(core, core_size, &st)) {
            mkt_meta_copy(out->error, sizeof out->error, "Malformed XML in DOCX.");
            ok = false;
        }
        free(core);
    }
    if (ok && has_app) {
        if (!parse_xml(app, app_size, &st)) {
            mkt_meta_copy(out->error, sizeof out->error, "Malformed XML in DOCX.");
            ok = false;
        }
    }
    free(app);
    if (!ok) return MKT_ERR_IO;

    /* Raw extracted values (first author string is enough for raw). */
    if (out->author_count > 0) {
        char joined[1024] = "";
        for (size_t i = 0; i < out->author_count; i++) {
            mkt_meta_append(joined, sizeof joined, out->authors[i], "; ");
        }
        mkt_meta_raw_add(out, "creator", joined);
    }
    if (out->pub_date[0]) out->pub_year = mkt_meta_year_from_date(out->pub_date);
    if (out->language[0]) mkt_meta_raw_add(out, "language", out->language);
    if (out->description[0]) mkt_meta_raw_add(out, "description", out->description);
    if (st.app_application[0]) mkt_meta_raw_add(out, "application", st.app_application);
    if (st.app_company[0]) mkt_meta_raw_add(out, "company", st.app_company);
    if (st.app_pages[0]) {
        mkt_meta_raw_add(out, "pages", st.app_pages);
        out->page_count = atoi(st.app_pages);
    }
    return MKT_OK;
}
