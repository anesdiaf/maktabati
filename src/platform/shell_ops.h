#ifndef MKT_PLATFORM_SHELL_OPS_H
#define MKT_PLATFORM_SHELL_OPS_H

#include <stdbool.h>

/* Open a file or folder with the system default application.
 * Takes a UTF-8 full path. Returns false when the system could not start it. */
bool mkt_platform_open_path(const char *utf8_path);

/* Show a file in the system file manager with the file selected.
 * Takes a UTF-8 full path. Returns false when the file manager could not start. */
bool mkt_platform_reveal_path(const char *utf8_path);

#endif /* MKT_PLATFORM_SHELL_OPS_H */
