#include "core/errors.h"

const char *mkt_error_name(mkt_error err) {
    switch (err) {
    case MKT_OK: return "ok";
    case MKT_ERR_IO: return "io";
    case MKT_ERR_MEMORY: return "memory";
    case MKT_ERR_PATH: return "path";
    case MKT_ERR_CONFIG: return "config";
    case MKT_ERR_UNSUPPORTED: return "unsupported";
    case MKT_ERR_NOT_FOUND: return "not_found";
    case MKT_ERR_EXISTS: return "exists";
    case MKT_ERR_NOT_EMPTY: return "not_empty";
    case MKT_ERR_PERMISSION: return "permission";
    case MKT_ERR_DEPTH: return "depth";
    }
    return "unknown";
}
