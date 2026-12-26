#ifndef MKT_PLATFORM_WIN_PATH_H
#define MKT_PLATFORM_WIN_PATH_H

#include <stdbool.h>
#include <string.h>
#include <wchar.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

/* Convert a UTF-8 path to a wide path. Paths of 260 characters or more get
 * the \\\\?\\ prefix so Windows can open them. The caller's buffer must be
 * large enough for the result. Returns false on failure. */
static inline bool mkt_win32_utf8_to_wide(const char *utf8, wchar_t *out, int cap) {
    if (!utf8 || !out || cap <= 0) return false;
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, NULL, 0);
    if (n <= 0 || n > cap) return false;
    if (!MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, cap)) return false;

    /* Windows file APIs with the \\?\ prefix require backslashes. */
    for (wchar_t *p = out; *p; p++) {
        if (*p == L'/') *p = L'\\';
    }

    /* Short paths do not need a prefix. */
    if (n < 260) return true;
    /* Already prefixed. */
    if (wcsncmp(out, L"\\\\?\\", 4) == 0) return true;

    int is_unc = (out[0] == L'\\' && out[1] == L'\\' && out[2] != L'?');
    int is_drive = (n >= 3 &&
                    ((out[0] >= L'A' && out[0] <= L'Z') ||
                     (out[0] >= L'a' && out[0] <= L'z')) &&
                    out[1] == L':' && (out[2] == L'\\' || out[2] == L'/'));

    if (!is_unc && !is_drive) return true;

    if (is_unc) {
        /* \\server\share -> \\?\UNC\server\share */
        int new_len = n + 6;
        if (new_len > cap) return false;
        memmove(out + 8, out + 2, (size_t)(n - 2) * sizeof(wchar_t));
        memcpy(out, L"\\\\?\\UNC\\", 8 * sizeof(wchar_t));
    } else {
        /* C:\path -> \\?\C:\path */
        int new_len = n + 4;
        if (new_len > cap) return false;
        memmove(out + 4, out, (size_t)n * sizeof(wchar_t));
        memcpy(out, L"\\\\?\\", 4 * sizeof(wchar_t));
    }
    return true;
}
#endif

#endif /* MKT_PLATFORM_WIN_PATH_H */
