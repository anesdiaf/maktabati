#include "metadata/metadata.h"

#include "metadata/meta_util.h"

#include <string.h>

void mkt_metadata_init(mkt_metadata *m) {
    if (!m) return;
    memset(m, 0, sizeof *m);
}

static void set_error(mkt_metadata *m, const char *text) {
    if (!m || m->error[0]) return;
    mkt_meta_copy(m->error, sizeof m->error, text);
}

mkt_error mkt_metadata_read(const char *path, const char *format, mkt_metadata *out) {
    if (!out) return MKT_ERR_IO;
    mkt_metadata_init(out);
    if (!path || !path[0] || !format) {
        set_error(out, "Missing file path.");
        return MKT_ERR_PATH;
    }

    mkt_error err;
    if (strcmp(format, "pdf") == 0) err = mkt_meta_read_pdf(path, out);
    else if (strcmp(format, "docx") == 0) err = mkt_meta_read_docx(path, out);
    else if (strcmp(format, "doc") == 0) err = mkt_meta_read_doc(path, out);
    else if (strcmp(format, "epub") == 0) err = mkt_meta_read_epub(path, out);
    else {
        set_error(out, "Unsupported book format.");
        return MKT_ERR_UNSUPPORTED;
    }

    if (err != MKT_OK) {
        char message[256];
        mkt_meta_copy(message, sizeof message, out->error);
        bool encrypted = out->encrypted;
        mkt_metadata_init(out);
        out->encrypted = encrypted;
        if (message[0]) mkt_meta_copy(out->error, sizeof out->error, message);
        return err;
    }
    mkt_meta_trim(out->title);
    mkt_meta_trim(out->publisher);
    mkt_meta_trim(out->language);
    mkt_meta_trim(out->description);
    mkt_meta_trim(out->identifiers);
    if (out->title[0]) out->title_source = MKT_META_SOURCE_DOCUMENT;
    mkt_meta_raw_finalize(out);
    return MKT_OK;
}
