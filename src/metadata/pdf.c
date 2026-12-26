#include "metadata/metadata.h"

#include "metadata/meta_util.h"

#include <pdfio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

typedef struct pdf_err_ctx {
    char message[256];
} pdf_err_ctx;

static bool pdf_on_error(pdfio_file_t *pdf, const char *message, void *data) {
    (void)pdf;
    pdf_err_ctx *ctx = data;
    if (ctx && message && !ctx->message[0]) {
        mkt_meta_copy(ctx->message, sizeof ctx->message, message);
    }
    return false;
}

static bool contains_ci(const char *haystack, const char *needle) {
    if (!haystack || !needle) return false;
    size_t nlen = strlen(needle);
    for (const char *p = haystack; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i]) {
            char a = p[i];
            char b = needle[i];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) break;
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

static void format_time(time_t t, char *out, size_t cap) {
    out[0] = '\0';
    if (t <= 0) return;
    struct tm *tm = gmtime(&t);
    if (!tm) return;
    strftime(out, cap, "%Y-%m-%dT%H:%M:%SZ", tm);
}

mkt_error mkt_meta_read_pdf(const char *path, mkt_metadata *out) {
    char narrow[1400];
    wchar_t temp_path[1400];
    if (!mkt_meta_pdf_path(path, narrow, sizeof narrow, temp_path,
                           sizeof temp_path / sizeof temp_path[0])) {
        mkt_meta_copy(out->error, sizeof out->error, "Cannot open PDF file with this path.");
        return MKT_ERR_IO;
    }

    pdf_err_ctx err_ctx;
    memset(&err_ctx, 0, sizeof err_ctx);
    pdfio_file_t *pdf = pdfioFileOpen(narrow, NULL, NULL, pdf_on_error, &err_ctx);
    if (!pdf) {
        if (contains_ci(err_ctx.message, "encrypt") || contains_ci(err_ctx.message, "password") ||
            contains_ci(err_ctx.message, "unlock")) {
            out->encrypted = true;
            mkt_meta_copy(out->error, sizeof out->error, "File is encrypted or password protected.");
        } else if (err_ctx.message[0]) {
            mkt_meta_copy(out->error, sizeof out->error, err_ctx.message);
        } else {
            mkt_meta_copy(out->error, sizeof out->error, "Not a valid PDF file.");
        }
        mkt_meta_pdf_path_done(temp_path);
        return MKT_ERR_IO;
    }

    const char *title = pdfioFileGetTitle(pdf);
    if (title && title[0]) mkt_meta_copy(out->title, sizeof out->title, title);

    const char *author = pdfioFileGetAuthor(pdf);
    if (author && author[0]) mkt_meta_add_authors_split(out, author);

    const char *subject = pdfioFileGetSubject(pdf);
    if (subject && subject[0]) {
        mkt_meta_copy(out->description, sizeof out->description, subject);
        mkt_meta_raw_add(out, "subject", subject);
    }

    const char *keywords = pdfioFileGetKeywords(pdf);
    if (keywords && keywords[0]) mkt_meta_raw_add(out, "keywords", keywords);

    const char *creator = pdfioFileGetCreator(pdf);
    if (creator && creator[0]) mkt_meta_raw_add(out, "creator", creator);

    const char *producer = pdfioFileGetProducer(pdf);
    if (producer && producer[0]) mkt_meta_raw_add(out, "producer", producer);

    const char *language = pdfioFileGetLanguage(pdf);
    if (language && language[0]) {
        mkt_meta_copy(out->language, sizeof out->language, language);
        mkt_meta_raw_add(out, "language", language);
    }

    char stamp[32];
    format_time(pdfioFileGetCreationDate(pdf), stamp, sizeof stamp);
    if (stamp[0]) mkt_meta_raw_add(out, "creation_date", stamp);
    format_time(pdfioFileGetModificationDate(pdf), stamp, sizeof stamp);
    if (stamp[0]) mkt_meta_raw_add(out, "modification_date", stamp);

    size_t pages = pdfioFileGetNumPages(pdf);
    if (pages > 0) {
        out->page_count = (int)pages;
        snprintf(stamp, sizeof stamp, "%lu", (unsigned long)pages);
        mkt_meta_raw_add(out, "pages", stamp);
    }

    const char *version = pdfioFileGetVersion(pdf);
    if (version && version[0]) mkt_meta_raw_add(out, "version", version);

    pdfio_encryption_t encryption = PDFIO_ENCRYPTION_NONE;
    pdfioFileGetPermissions(pdf, &encryption);
    if (encryption != PDFIO_ENCRYPTION_NONE) out->encrypted = true;

    pdfioFileClose(pdf);
    mkt_meta_pdf_path_done(temp_path);

    if (out->author_count > 0) {
        char joined[1024] = "";
        for (size_t i = 0; i < out->author_count; i++) {
            mkt_meta_append(joined, sizeof joined, out->authors[i], "; ");
        }
        mkt_meta_raw_add(out, "author", joined);
    }
    return MKT_OK;
}
