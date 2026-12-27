#ifndef MKT_PLATFORM_HTTP_DOWNLOAD_H
#define MKT_PLATFORM_HTTP_DOWNLOAD_H

#include <stdbool.h>

/* Download url into dest_path. Returns true on success. The caller must ensure
 * the parent directory of dest_path exists. On failure dest_path is removed. */
bool mkt_http_download(const char *url, const char *dest_path);

#endif /* MKT_PLATFORM_HTTP_DOWNLOAD_H */