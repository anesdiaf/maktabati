#ifndef MKT_LIBRARY_IMPORTER_H
#define MKT_LIBRARY_IMPORTER_H

#include "core/errors.h"

#include <stdbool.h>

typedef enum mkt_import_mode {
    MKT_IMPORT_COPY = 0,
    MKT_IMPORT_MOVE
} mkt_import_mode;

/* What to do when the destination already has a file with the same name. */
typedef enum mkt_import_conflict {
    MKT_IMPORT_KEEP_BOTH = 0, /* keep both files; the new one gets a free name */
    MKT_IMPORT_OVERWRITE,     /* replace the existing destination file safely */
    MKT_IMPORT_SKIP           /* do not import the file (handled by the job/UI) */
} mkt_import_conflict;

typedef struct mkt_import_result {
    bool renamed;              /* the destination name changed to avoid a clash */
    char dest_filename[256];   /* final file name at the destination */
    char dest_rel_path[1024];  /* path relative to the library root, with '/' */
} mkt_import_result;

/* Import one file into a category folder under root.
 * dest_rel is the category path relative to root; NULL or "" means the root
 * folder itself (no category). It must already exist.
 * Only .pdf, .doc, .docx and .epub files (any case) are accepted.
 * MKT_IMPORT_KEEP_BOTH never overwrites: a free name like "Book (2).pdf" is
 * chosen instead, and result->renamed is set.
 * MKT_IMPORT_OVERWRITE replaces an existing destination file through a safe
 * temporary file. If the source is already the destination file, nothing is
 * copied or deleted.
 * MKT_IMPORT_SKIP is not accepted here; the job handles it before calling.
 * Copy copies the file. Move copies it safely first, then deletes the source
 * only after the copy is complete. On failure the source file is kept. */
mkt_error mkt_import_file(const char *root, const char *dest_rel,
                          const char *source_path, mkt_import_mode mode,
                          mkt_import_conflict conflict, mkt_import_result *out);

/* True when the destination folder already holds a file with the source name. */
bool mkt_import_dest_exists(const char *root, const char *dest_rel,
                            const char *source_path);

#endif /* MKT_LIBRARY_IMPORTER_H */
