#ifndef MKT_PLATFORM_DATA_DIR_H
#define MKT_PLATFORM_DATA_DIR_H

#include <stdbool.h>
#include <stddef.h>

/* Resolve the app data folder (UTF-8, no trailing separator).
 * Order: MAKTABATI_DATA_DIR env var, else the OS default:
 *   Windows: %LOCALAPPDATA%\Maktabati
 *   macOS/Linux: ~/.local/share/maktabati
 * Does not create the folder. Returns false if out is too small. */
bool mkt_data_dir(char *out, size_t cap);

/* Join a and b with the OS separator. Returns false if out is too small. */
bool mkt_path_join(const char *a, const char *b, char *out, size_t cap);

/* Create one directory (UTF-8 path). Succeeds if it already exists.
 * Does not create parent folders. */
bool mkt_dir_create(const char *utf8_path);

/* Full path of a system font file, e.g. "segoeui.ttf", under the OS fonts
 * folder. Returns false if the system fonts folder cannot be resolved. */
bool mkt_system_font_path(const char *filename, char *out, size_t cap);

/* Case-folding key for a relative path: lower case on Windows, unchanged on
 * case-sensitive systems. Returns false if out is too small. */
bool mkt_path_key(const char *rel_path, char *out, size_t cap);

/* Full path of a cached font file:
 * <app data>/fonts/<family>/<filename>. Returns false on failure. */
bool mkt_font_cache_path(const char *family, const char *filename,
                         char *out, size_t cap);

#endif /* MKT_PLATFORM_DATA_DIR_H */
