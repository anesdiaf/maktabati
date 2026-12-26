#ifndef MKT_LIBRARY_COVER_STORE_H
#define MKT_LIBRARY_COVER_STORE_H

#include "core/errors.h"
#include "metadata/cover.h"
#include "storage/db.h"

#include <stdbool.h>
#include <stddef.h>

/* Size of cached cover thumbnails (fit box, aspect ratio kept). */
#define MKT_COVER_THUMB_W 240
#define MKT_COVER_THUMB_H 360

/* Resolve a stored relative cache path (for example "covers/book-3.jpg") to
 * a full UTF-8 path under the app data folder. */
bool mkt_cover_store_abs(const char *rel_path, char *out, size_t cap);

/* Full UTF-8 path of the cached thumbnail for a book. */
bool mkt_cover_store_thumb_abs(long long book_id, char *out, size_t cap);

/* Save a cover image into the app cover cache and write its thumbnail.
 * Replaces the book's cached cover file and leaves stale extensions removed.
 * On success rel_out receives the relative cache path. */
bool mkt_cover_store_save(long long book_id, const mkt_cover_image *img,
                          char *rel_out, size_t rel_cap);

/* Remove all cached cover and thumbnail files for a book. Never touches book
 * documents or the user's original cover image. */
void mkt_cover_store_remove(long long book_id);

/* Extract a cover for one book or generate one from its title, save it, and
 * update the book record. A custom cover is never replaced. A failure here
 * does not affect the book record or indexing. */
mkt_error mkt_cover_store_process(mkt_db *db, long long book_id, const char *doc_path,
                                  const char *format, const char *title, const char *author);

/* Copy a user-selected JPEG or PNG image into the cover cache as a custom
 * cover for the book. The source file is only read. The custom cover is kept
 * by later scans. */
mkt_error mkt_book_set_custom_cover(mkt_db *db, long long book_id, const char *image_path);

#endif /* MKT_LIBRARY_COVER_STORE_H */
