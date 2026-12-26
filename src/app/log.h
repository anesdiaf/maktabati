#ifndef MKT_APP_LOG_H
#define MKT_APP_LOG_H

#include <stdbool.h>

typedef enum mkt_log_level {
    MKT_LOG_INFO = 0,
    MKT_LOG_WARN,
    MKT_LOG_ERROR
} mkt_log_level;

/* Open the log file for append. Rotates to "<path>.old" when the file is
 * larger than 1 MB. Logging is a no-op until this succeeds. */
bool mkt_log_open(const char *path);

void mkt_log_close(void);

/* Thread-safe. Writes one line: local time, level, message. */
void mkt_log_write(mkt_log_level level, const char *fmt, ...);

#define MKT_LOG_INFO(...) mkt_log_write(MKT_LOG_INFO, __VA_ARGS__)
#define MKT_LOG_WARN(...) mkt_log_write(MKT_LOG_WARN, __VA_ARGS__)
#define MKT_LOG_ERROR(...) mkt_log_write(MKT_LOG_ERROR, __VA_ARGS__)

#endif /* MKT_APP_LOG_H */
