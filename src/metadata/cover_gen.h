#ifndef MKT_METADATA_COVER_GEN_H
#define MKT_METADATA_COVER_GEN_H

#include "metadata/cover.h"

#include <stdbool.h>

/* Render a generated cover image for a book without an extractable cover.
 * title is required (the caller uses the file name when the document has no
 * title). author may be NULL or empty. On success out holds a JPEG image.
 * Non-Latin scripts are drawn with the system font's glyphs without shaping
 * (full Arabic shaping and RTL layout arrive with localization). */
bool mkt_cover_generate(const char *title, const char *author, mkt_cover_image *out);

#endif /* MKT_METADATA_COVER_GEN_H */
