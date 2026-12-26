#ifndef MKT_LIBRARY_CATEGORY_FS_H
#define MKT_LIBRARY_CATEGORY_FS_H

#include "core/errors.h"

#include <stdbool.h>
#include <stddef.h>

#define MKT_CATEGORY_MAX_DEPTH 20

/* A list of UTF-8 relative folder paths with '/' separators. */
typedef struct mkt_relpath_list {
    char **items;
    size_t count;
    size_t cap;
} mkt_relpath_list;

void mkt_relpath_list_free(mkt_relpath_list *list);

/* A single folder name: not empty, no path separators or invalid characters,
 * not "." or "..", no trailing space or dot, not a reserved Windows name. */
bool mkt_category_name_valid(const char *name);

/* A category relative path: valid names separated by '/', 1..20 levels.
 * On success, depth_out (optional) gets the number of levels. */
mkt_error mkt_category_relpath_valid(const char *rel_path, int *depth_out);

/* List real subfolders under root, up to 20 levels deep, sorted by path.
 * Skips symlinks and junctions. Folders deeper than the limit are reported in
 * the log and left out. Returns MKT_ERR_NOT_FOUND or MKT_ERR_PATH when root is
 * missing or not a folder. */
mkt_error mkt_category_fs_list(const char *root, mkt_relpath_list *out);

/* True when a file name ends with .pdf, .doc, .docx, or .epub (any case). */
bool mkt_book_filename_supported(const char *filename);

/* Lower-case format name ("pdf", "doc", "docx", "epub") for a file name,
 * or NULL when the extension is not supported. */
const char *mkt_book_format_from_name(const char *filename);

/* Count supported book files that sit directly in root (not in subfolders).
 * The scan is not recursive. */
mkt_error mkt_category_fs_count_root_books(const char *root, size_t *count_out);

bool mkt_category_fs_exists(const char *root, const char *rel_path);

/* Create one folder under root. The parent folder must already exist. */
mkt_error mkt_category_fs_create(const char *root, const char *rel_path);

/* Rename a folder under root. Destination must not exist. */
mkt_error mkt_category_fs_rename(const char *root, const char *old_rel, const char *new_rel);

/* Delete a folder only when it is completely empty. Never removes files. */
mkt_error mkt_category_fs_delete_empty(const char *root, const char *rel_path);

#endif /* MKT_LIBRARY_CATEGORY_FS_H */
