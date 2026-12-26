#ifndef MKT_LIBRARY_BOOK_OPS_H
#define MKT_LIBRARY_BOOK_OPS_H

#include "core/errors.h"
#include "library/importer.h"

#include <stdbool.h>

/* Safe book file operations inside the library root.
 * Every path that changes files does the filesystem work first. The caller
 * updates the database only after the filesystem step succeeds. */

/* Move or copy one book inside the library.
 * source_rel is the book path relative to root (with '/'), e.g. "Fiction/a.pdf"
 * or "a.pdf" for a file in the root. dest_rel is the destination category
 * folder relative to root; NULL or "" means the root folder.
 * The file name is kept, or changed on a name clash as `conflict` says
 * (keep both gives "Book (2).pdf", overwrite replaces safely).
 * Moving uses a safe copy and then removes the source, so cross-volume moves
 * work and a failed move keeps the source file. */
mkt_error mkt_book_relocate(const char *root, const char *source_rel,
                            const char *dest_rel, mkt_import_mode mode,
                            mkt_import_conflict conflict,
                            mkt_import_result *out);

/* Delete one book file from disk after the user confirmed it. Never deletes
 * folders or paths outside root. Returns MKT_ERR_NOT_FOUND when the file is
 * already gone, MKT_ERR_PERMISSION when it is locked or not allowed. */
mkt_error mkt_book_delete_file(const char *root, const char *rel_path);

/* Read the file size and modification time (nanoseconds) of a book file.
 * A missing file returns MKT_ERR_NOT_FOUND. */
mkt_error mkt_book_file_info(const char *root, const char *rel_path,
                             long long *file_size_out, long long *mtime_ns_out);

#endif /* MKT_LIBRARY_BOOK_OPS_H */
