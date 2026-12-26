#ifndef MKT_METADATA_METADATA_H
#define MKT_METADATA_METADATA_H

#include "core/errors.h"

#include <stdbool.h>
#include <stddef.h>

#define MKT_META_MAX_AUTHORS 16
#define MKT_META_TITLE_CAP 1024
#define MKT_META_AUTHOR_CAP 256
#define MKT_META_TEXT_CAP 1024
#define MKT_META_DESC_CAP 4096
#define MKT_META_RAW_CAP 4096

/* Where a metadata value came from. NONE means there is no value. */
typedef enum mkt_meta_source {
    MKT_META_SOURCE_NONE = 0,
    MKT_META_SOURCE_DOCUMENT,
    MKT_META_SOURCE_USER,
    MKT_META_SOURCE_FILENAME
} mkt_meta_source;

/* Values extracted from one document. Empty strings mean "missing". Readers
 * never fill missing values with guesses. All text is UTF-8. */
typedef struct mkt_metadata {
    char title[MKT_META_TITLE_CAP];
    mkt_meta_source title_source;
    char authors[MKT_META_MAX_AUTHORS][MKT_META_AUTHOR_CAP];
    size_t author_count;
    char publisher[512];
    char pub_date[64];   /* raw date text as found in the file */
    int pub_year;        /* 0 when the file has no usable year */
    char language[64];
    char identifiers[MKT_META_TEXT_CAP];
    char description[MKT_META_DESC_CAP];
    char raw[MKT_META_RAW_CAP]; /* JSON object with raw extracted values */
    int page_count;      /* number of pages when the format provides one */
    bool encrypted;      /* file looks encrypted or password protected */
    char error[256];     /* non-empty when reading failed */
} mkt_metadata;

/* Clear all fields. */
void mkt_metadata_init(mkt_metadata *m);

/* Read metadata for one file. path is an absolute UTF-8 path. format is
 * "pdf", "doc", "docx" or "epub".
 * MKT_OK: reading finished (metadata may still be empty).
 * MKT_ERR_UNSUPPORTED: unknown format.
 * MKT_ERR_IO / MKT_ERR_PATH / MKT_ERR_MEMORY: the file is unreadable,
 * corrupt, encrypted or out of limits. out->error has a short reason. */
mkt_error mkt_metadata_read(const char *path, const char *format, mkt_metadata *out);

/* Format readers. Used by mkt_metadata_read and by tests. */
mkt_error mkt_meta_read_pdf(const char *path, mkt_metadata *out);
mkt_error mkt_meta_read_docx(const char *path, mkt_metadata *out);
mkt_error mkt_meta_read_doc(const char *path, mkt_metadata *out);
mkt_error mkt_meta_read_epub(const char *path, mkt_metadata *out);

#endif /* MKT_METADATA_METADATA_H */
