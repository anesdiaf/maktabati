#ifndef MKT_METADATA_COVER_H
#define MKT_METADATA_COVER_H

#include "core/errors.h"

#include <stdbool.h>
#include <stddef.h>

#define MKT_COVER_MAX_BYTES (8u * 1024u * 1024u)

/* Cover or preview image bytes extracted from a document. */
typedef struct mkt_cover_image {
    unsigned char *data;
    size_t size;
    char ext[8]; /* "jpg" or "png" */
    int width;
    int height;
} mkt_cover_image;

void mkt_cover_image_free(mkt_cover_image *img);

/* Extract an embedded cover or preview image for one file. path is an absolute
 * UTF-8 path. format is "pdf", "doc", "docx" or "epub".
 * MKT_OK: out holds a valid JPEG or PNG image.
 * MKT_ERR_UNSUPPORTED: this format has no extractable preview (DOC), or the
 *   file has no suitable image.
 * MKT_ERR_IO / MKT_ERR_PATH / MKT_ERR_MEMORY: the file is unreadable, corrupt,
 *   encrypted or out of limits. out is empty. */
mkt_error mkt_cover_extract(const char *path, const char *format, mkt_cover_image *out);

/* Validate image bytes and fill the fields of out. Takes ownership of data
 * (frees it on failure). Used by the format readers. */
bool mkt_cover_adopt(mkt_cover_image *out, unsigned char *data, size_t size);

/* Format readers, used by mkt_cover_extract and by tests. */
mkt_error mkt_cover_read_pdf(const char *path, mkt_cover_image *out);
mkt_error mkt_cover_read_epub(const char *path, mkt_cover_image *out);
mkt_error mkt_cover_read_docx(const char *path, mkt_cover_image *out);

#endif /* MKT_METADATA_COVER_H */
