#ifndef MKT_METADATA_META_UTIL_H
#define MKT_METADATA_META_UTIL_H

#include "metadata/metadata.h"

#include <stdbool.h>
#include <stdio.h>
#include <wchar.h>

/* Open a file read-only by UTF-8 path (wide API on Windows). */
FILE *mkt_meta_fopen(const char *utf8_path);

/* Build a narrow (ANSI) path that pdfio can open. For non-ASCII paths on
 * Windows it tries the 8.3 short path, then a temporary copy with an ASCII
 * name in the temp folder. temp_path holds the copy to delete, or L"". */
bool mkt_meta_pdf_path(const char *utf8_path, char *narrow, size_t narrow_cap,
                       wchar_t *temp_path, size_t temp_cap);
void mkt_meta_pdf_path_done(wchar_t *temp_path);

/* Remove leading and trailing ASCII whitespace in place and collapse
 * embedded newlines/tabs into single spaces. */
void mkt_meta_trim(char *s);

/* Copy src into dst with truncation. Returns true when src was non-empty. */
bool mkt_meta_copy(char *dst, size_t cap, const char *src);

/* Append value to dst with sep between values. Long values are cut. */
void mkt_meta_append(char *dst, size_t cap, const char *value, const char *sep);

/* Parse a year (1..9999) from the start of a date string. Handles
 * "YYYY", "YYYY-MM-DD", "D:YYYYMMDD..." and similar. Returns 0 if none. */
int mkt_meta_year_from_date(const char *date);

/* Add one author name (trimmed). Ignores empty names and duplicates. */
void mkt_meta_add_author(mkt_metadata *m, const char *name);

/* Split a free-form author string on ';' and newlines and add each name. */
void mkt_meta_add_authors_split(mkt_metadata *m, const char *value);

/* Add one key/value pair to the raw JSON object in m->raw. */
void mkt_meta_raw_add(mkt_metadata *m, const char *key, const char *value);

/* Close the raw JSON object when at least one pair was added. */
void mkt_meta_raw_finalize(mkt_metadata *m);

#endif /* MKT_METADATA_META_UTIL_H */
