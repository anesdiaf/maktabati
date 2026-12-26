#ifndef MKT_METADATA_ZIP_UTIL_H
#define MKT_METADATA_ZIP_UTIL_H

#include <stdbool.h>
#include <stddef.h>

/* Read one ZIP entry (EPUB, DOCX) into a malloc buffer.
 * Entry names are matched case-insensitively as a fallback.
 * Returns false for a bad archive, a missing entry, an oversized entry or
 * any decompression error. The caller frees *out. */
bool mkt_zip_extract(const char *utf8_path, const char *entry_name,
                     size_t max_size, unsigned char **out, size_t *out_size);

/* True when the archive opens and contains the entry. */
bool mkt_zip_has_entry(const char *utf8_path, const char *entry_name);

#endif /* MKT_METADATA_ZIP_UTIL_H */
