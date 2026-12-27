#ifndef MKT_PLATFORM_HTTP_DOWNLOAD_H
#define MKT_PLATFORM_HTTP_DOWNLOAD_H

#include <stdbool.h>

/* Download url into dest_path. Returns true on success. The caller must ensure
 * the parent directory of dest_path exists. On failure dest_path is removed. */
bool mkt_http_download(const char *url, const char *dest_path);

typedef void (*mkt_http_progress_cb)(void *user, double fraction);
bool mkt_http_download_ex(const char *url, const char *dest_path,
                          mkt_http_progress_cb progress, void *user);

#endif /* MKT_PLATFORM_HTTP_DOWNLOAD_H */