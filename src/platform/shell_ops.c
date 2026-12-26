#include "platform/shell_ops.h"

#include <stdio.h>
#include <wchar.h>
#include "platform/win_path.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#endif

#ifdef _WIN32
static bool to_wide(const char *utf8, wchar_t *out, int cap) {
    if (!utf8 || utf8[0] == '\0') return false;
    return mkt_win32_utf8_to_wide(utf8, out, cap);
}
#endif

bool mkt_platform_open_path(const char *utf8_path) {
#ifdef _WIN32
    wchar_t path_w[2200];
    if (!to_wide(utf8_path, path_w, (int)(sizeof path_w / sizeof path_w[0]))) return false;
    HINSTANCE result = ShellExecuteW(NULL, L"open", path_w, NULL, NULL, SW_SHOWNORMAL);
    return (INT_PTR)result > 32;
#else
    (void)utf8_path;
    return false;
#endif
}

bool mkt_platform_reveal_path(const char *utf8_path) {
#ifdef _WIN32
    wchar_t path_w[2200];
    if (!to_wide(utf8_path, path_w, (int)(sizeof path_w / sizeof path_w[0]))) return false;
    wchar_t args[2400];
    int n = swprintf(args, sizeof args / sizeof args[0], L"/select,\"%ls\"", path_w);
    if (n <= 0) return false;
    HINSTANCE result = ShellExecuteW(NULL, L"open", L"explorer.exe", args, NULL, SW_SHOWNORMAL);
    return (INT_PTR)result > 32;
#else
    (void)utf8_path;
    return false;
#endif
}
