#ifndef MKT_CORE_ERRORS_H
#define MKT_CORE_ERRORS_H

typedef enum mkt_error {
    MKT_OK = 0,
    MKT_ERR_IO,
    MKT_ERR_MEMORY,
    MKT_ERR_PATH,
    MKT_ERR_CONFIG,
    MKT_ERR_UNSUPPORTED,
    MKT_ERR_NOT_FOUND,
    MKT_ERR_EXISTS,
    MKT_ERR_NOT_EMPTY,
    MKT_ERR_PERMISSION,
    MKT_ERR_DEPTH
} mkt_error;

/* Short stable name for logs and tests. Never NULL. */
const char *mkt_error_name(mkt_error err);

#endif /* MKT_CORE_ERRORS_H */
