#include "platform/http_download.h"
#include "platform/data_dir.h"
#include "platform/win_path.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#endif

bool mkt_http_download(const char *url, const char *dest_path) {
    return mkt_http_download_ex(url, dest_path, NULL, NULL);
}

bool mkt_http_download_ex(const char *url, const char *dest_path,
                          mkt_http_progress_cb progress, void *user) {
#ifdef _WIN32
    if (!url || !dest_path || !dest_path[0]) return false;

    /* Crack the URL. */
    URL_COMPONENTS uc;
    memset(&uc, 0, sizeof uc);
    uc.dwStructSize = sizeof uc;
    wchar_t host[512];
    wchar_t path[4096];
    uc.lpszHostName = host;
    uc.dwHostNameLength = (DWORD)(sizeof host / sizeof host[0]);
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = (DWORD)(sizeof path / sizeof path[0]);
    /* No extra info capture; URLs here have no query string. */

    wchar_t wurl[8192];
    int wn = MultiByteToWideChar(CP_UTF8, 0, url, -1, wurl, (int)(sizeof wurl / sizeof wurl[0]));
    if (wn <= 0) return false;

    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) return false;

    wchar_t *full_path = uc.lpszUrlPath ? uc.lpszUrlPath : L"/";

    HINTERNET session = WinHttpOpen(L"Maktabati/1.0",
                                    WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;

    HINTERNET connect = WinHttpConnect(session, host, uc.nPort, 0);
    if (!connect) { WinHttpCloseHandle(session); return false; }

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET request = WinHttpOpenRequest(connect, L"GET", full_path, NULL,
                                          WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!request) {
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return false;
    }

    BOOL ok = WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                 WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (ok) ok = WinHttpReceiveResponse(request, NULL);

    bool success = false;
    if (ok) {
        DWORD status = 0;
        DWORD sz = sizeof status;
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
        if (status == 200) {
            DWORD content_length = 0;
            DWORD cl_sz = sizeof content_length;
            WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &content_length, &cl_sz,
                                WINHTTP_NO_HEADER_INDEX);
            /* Write to temp file. */
            char tmp_path[2048];
            snprintf(tmp_path, sizeof tmp_path, "%s.tmp", dest_path);
            wchar_t wtmp[2048];
            if (mkt_win32_utf8_to_wide(tmp_path, wtmp, (int)(sizeof wtmp / sizeof wtmp[0]))) {
                HANDLE hf = CreateFileW(wtmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                                        FILE_ATTRIBUTE_NORMAL, NULL);
                if (hf != INVALID_HANDLE_VALUE) {
                    char buf[65536];
                    DWORD read = 0;
                    DWORD written = 0;
                    bool write_ok = true;
                    size_t total = 0;
                    for (;;) {
                        if (!WinHttpReadData(request, buf, sizeof buf, &read)) { write_ok = false; break; }
                        if (read == 0) break;
                        if (!WriteFile(hf, buf, read, &written, NULL) || written != read) { write_ok = false; break; }
                        total += read;
                        if (progress) {
                            if (content_length > 0)
                                progress(user, (double)total / (double)content_length);
                            else
                                progress(user, -1.0);
                        }
                    }
                    CloseHandle(hf);
                    if (write_ok && total > 0) {
                        /* Rename temp -> dest. */
                        wchar_t wdest[2048];
                        if (mkt_win32_utf8_to_wide(dest_path, wdest, (int)(sizeof wdest / sizeof wdest[0]))) {
                            DeleteFileW(wdest);
                            if (MoveFileW(wtmp, wdest)) success = true;
                        }
                    }
                    if (!success) DeleteFileW(wtmp);
                }
            }
        }
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return success;
#else
    (void)url;
    (void)dest_path;
    return false;
#endif
}