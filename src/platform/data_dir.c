#include "platform/data_dir.h"
#include "platform/win_path.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static bool copy_out(const char *src, char *out, size_t cap) {
    size_t len = strlen(src);
    if (len == 0 || len >= cap) return false;
    memcpy(out, src, len + 1);
    return true;
}

#ifdef _WIN32
/* Read an environment variable as UTF-8. Returns false when it is missing or empty. */
static bool env_utf8(const wchar_t *name, char *out, size_t cap) {
    wchar_t wide[1024];
    DWORD n = GetEnvironmentVariableW(name, wide, (DWORD)(sizeof wide / sizeof wide[0]));
    if (n == 0 || n >= sizeof wide / sizeof wide[0]) return false;
    int bytes = WideCharToMultiByte(CP_UTF8, 0, wide, (int)n, out, (int)cap, NULL, NULL);
    if (bytes <= 0 || (size_t)bytes >= cap) return false;
    out[bytes] = '\0';
    return true;
}

static bool to_wide(const char *utf8, wchar_t *out, int cap) {
    return mkt_win32_utf8_to_wide(utf8, out, cap);
}
#endif

bool mkt_data_dir(char *out, size_t cap) {
    char base[1024];
    const char *override = getenv("MAKTABATI_DATA_DIR");
    if (override && override[0] != '\0') return copy_out(override, out, cap);

#ifdef _WIN32
    if (env_utf8(L"LOCALAPPDATA", base, sizeof base)) {
        return mkt_path_join(base, "Maktabati", out, cap);
    }
    return false;
#else
    const char *home = getenv("HOME");
    if (!home || home[0] == '\0') return false;
    return mkt_path_join(home, ".local/share/maktabati", out, cap);
#endif
}

bool mkt_path_join(const char *a, const char *b, char *out, size_t cap) {
#ifdef _WIN32
    const char sep = '\\';
#else
    const char sep = '/';
#endif
    size_t la = strlen(a);
    size_t lb = strlen(b);
    bool need_sep = la > 0 && a[la - 1] != '/' && a[la - 1] != '\\';
    size_t total = la + (need_sep ? 1 : 0) + lb;
    if (la == 0 || lb == 0 || total >= cap) return false;
    memcpy(out, a, la);
    size_t pos = la;
    if (need_sep) out[pos++] = sep;
    memcpy(out + pos, b, lb + 1);
    return true;
}

bool mkt_dir_create(const char *utf8_path) {
#ifdef _WIN32
    wchar_t wide[1024];
    if (!to_wide(utf8_path, wide, (int)(sizeof wide / sizeof wide[0]))) return false;
    if (CreateDirectoryW(wide, NULL)) return true;
    return GetLastError() == ERROR_ALREADY_EXISTS;
#else
    (void)utf8_path;
    return false;
#endif
}

bool mkt_system_font_path(const char *filename, char *out, size_t cap) {
#ifdef _WIN32
    if (!filename || filename[0] == '\0') return false;
    wchar_t windir[512];
    UINT n = GetWindowsDirectoryW(windir, (UINT)(sizeof windir / sizeof windir[0]));
    if (n == 0 || n >= sizeof windir / sizeof windir[0]) return false;
    char windir_utf8[1024];
    int bytes = WideCharToMultiByte(CP_UTF8, 0, windir, (int)n, windir_utf8,
                                    (int)sizeof windir_utf8, NULL, NULL);
    if (bytes <= 0 || (size_t)bytes >= sizeof windir_utf8) return false;
    windir_utf8[bytes] = '\0';
    char fonts_dir[1100];
    if (!mkt_path_join(windir_utf8, "Fonts", fonts_dir, sizeof fonts_dir)) return false;
    return mkt_path_join(fonts_dir, filename, out, cap);
#else
    (void)filename;
    (void)out;
    (void)cap;
    return false;
#endif
}

bool mkt_path_key(const char *rel_path, char *out, size_t cap) {
    if (!rel_path || !out || cap == 0) return false;
#ifdef _WIN32
    wchar_t wide[1024];
    if (MultiByteToWideChar(CP_UTF8, 0, rel_path, -1, wide,
                            (int)(sizeof wide / sizeof wide[0])) <= 0) {
        return false;
    }
    CharLowerBuffW(wide, (DWORD)wcslen(wide));
    int bytes = WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, (int)cap, NULL, NULL);
    return bytes > 0;
#else
    size_t len = strlen(rel_path);
    if (len >= cap) return false;
    memcpy(out, rel_path, len + 1);
    return true;
#endif
}

bool mkt_font_cache_path(const char *family, const char *filename,
                         char *out, size_t cap) {
    if (!family || !family[0] || !filename || !filename[0] || !out || cap == 0) return false;
    char base[1024];
    if (!mkt_data_dir(base, sizeof base)) return false;
    char fonts[1200];
    if (!mkt_path_join(base, "fonts", fonts, sizeof fonts)) return false;
    char fam[1200];
    if (!mkt_path_join(fonts, family, fam, sizeof fam)) return false;
    return mkt_path_join(fam, filename, out, cap);
}
