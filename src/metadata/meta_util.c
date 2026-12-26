#include "metadata/meta_util.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "platform/win_path.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

FILE *mkt_meta_fopen(const char *utf8_path) {
    if (!utf8_path || !utf8_path[0]) return NULL;
#ifdef _WIN32
    wchar_t wide[1400];
    if (!mkt_win32_utf8_to_wide(utf8_path, wide,
                                 (int)(sizeof wide / sizeof wide[0]))) {
        return NULL;
    }
    return _wfopen(wide, L"rb");
#else
    return fopen(utf8_path, "rb");
#endif
}

#ifdef _WIN32
static bool meta_is_ascii(const char *s) {
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p >= 0x80) return false;
    }
    return true;
}

static bool meta_wide_to_ansi_ascii(const wchar_t *wide, char *out, size_t cap) {
    int n = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, wide, -1, out, (int)cap, NULL, NULL);
    if (n <= 0) return false;
    return meta_is_ascii(out);
}
#endif

bool mkt_meta_pdf_path(const char *utf8_path, char *narrow, size_t narrow_cap,
                       wchar_t *temp_path, size_t temp_cap) {
    if (!utf8_path || !narrow || narrow_cap == 0) return false;
#ifdef _WIN32
    temp_path[0] = L'\0';
    if (meta_is_ascii(utf8_path)) {
        snprintf(narrow, narrow_cap, "%s", utf8_path);
        return true;
    }
    wchar_t wide[1400];
    if (!mkt_win32_utf8_to_wide(utf8_path, wide,
                                 (int)(sizeof wide / sizeof wide[0]))) {
        return false;
    }
    wchar_t short_wide[1400];
    if (GetShortPathNameW(wide, short_wide, (DWORD)(sizeof short_wide / sizeof short_wide[0])) > 0) {
        if (meta_wide_to_ansi_ascii(short_wide, narrow, narrow_cap)) return true;
    }
    wchar_t temp_dir[1024];
    DWORD n = GetTempPathW((DWORD)(sizeof temp_dir / sizeof temp_dir[0]), temp_dir);
    if (n == 0 || n >= sizeof temp_dir / sizeof temp_dir[0]) return false;
    static volatile LONG counter = 0;
    LONG id = InterlockedIncrement(&counter);
    swprintf(temp_path, temp_cap, L"%lsmkt-meta-%lu-%ld.pdf",
             temp_dir, (unsigned long)GetCurrentProcessId(), (long)id);
    if (!CopyFileW(wide, temp_path, FALSE)) {
        temp_path[0] = L'\0';
        return false;
    }
    if (!meta_wide_to_ansi_ascii(temp_path, narrow, narrow_cap)) {
        DeleteFileW(temp_path);
        temp_path[0] = L'\0';
        return false;
    }
    return true;
#else
    (void)temp_path;
    (void)temp_cap;
    return mkt_meta_copy(narrow, narrow_cap, utf8_path);
#endif
}

void mkt_meta_pdf_path_done(wchar_t *temp_path) {
#ifdef _WIN32
    if (temp_path && temp_path[0]) DeleteFileW(temp_path);
#else
    (void)temp_path;
#endif
}

void mkt_meta_trim(char *s) {
    if (!s) return;
    /* Collapse any whitespace run into one space and trim the ends. */
    char *src = s;
    char *dst = s;
    bool pending_space = false;
    while (*src) {
        unsigned char c = (unsigned char)*src;
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c < 0x20) {
            if (dst != s) pending_space = true;
        } else {
            if (pending_space) *dst++ = ' ';
            pending_space = false;
            *dst++ = *src;
        }
        src++;
    }
    *dst = '\0';
}

bool mkt_meta_copy(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return false;
    dst[0] = '\0';
    if (!src) return false;
    size_t len = strlen(src);
    if (len == 0) return false;
    if (len >= cap) len = cap - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
    return true;
}

void mkt_meta_append(char *dst, size_t cap, const char *value, const char *sep) {
    if (!dst || cap == 0 || !value || !value[0]) return;
    size_t used = strlen(dst);
    if (used + 1 >= cap) return;
    size_t sep_len = (used > 0 && sep) ? strlen(sep) : 0;
    if (used + sep_len + 1 >= cap) return;
    if (sep_len) {
        memcpy(dst + used, sep, sep_len);
        used += sep_len;
    }
    size_t room = cap - used - 1;
    size_t len = strlen(value);
    if (len > room) len = room;
    memcpy(dst + used, value, len);
    dst[used + len] = '\0';
}

int mkt_meta_year_from_date(const char *date) {
    if (!date) return 0;
    const char *p = date;
    while (*p == ' ' || *p == '\t') p++;
    if (p[0] == 'D' && p[1] == ':') p += 2;
    if (!isdigit((unsigned char)p[0]) || !isdigit((unsigned char)p[1]) ||
        !isdigit((unsigned char)p[2]) || !isdigit((unsigned char)p[3])) {
        return 0;
    }
    int year = (p[0] - '0') * 1000 + (p[1] - '0') * 100 +
               (p[2] - '0') * 10 + (p[3] - '0');
    if (year < 1 || year > 9999) return 0;
    /* Reject a longer digit run that is clearly not a year prefix. */
    return year;
}

void mkt_meta_add_author(mkt_metadata *m, const char *name) {
    if (!m || !name) return;
    char buf[MKT_META_AUTHOR_CAP];
    if (!mkt_meta_copy(buf, sizeof buf, name)) return;
    mkt_meta_trim(buf);
    if (!buf[0]) return;
    for (size_t i = 0; i < m->author_count; i++) {
        if (strcmp(m->authors[i], buf) == 0) return;
    }
    if (m->author_count >= MKT_META_MAX_AUTHORS) return;
    snprintf(m->authors[m->author_count], sizeof m->authors[m->author_count], "%s", buf);
    m->author_count++;
}

void mkt_meta_add_authors_split(mkt_metadata *m, const char *value) {
    if (!m || !value) return;
    const char *p = value;
    while (*p) {
        const char *start = p;
        while (*p && *p != ';' && *p != '\n' && *p != '\r') p++;
        size_t len = (size_t)(p - start);
        if (len > 0) {
            char buf[MKT_META_AUTHOR_CAP];
            size_t copy = len < sizeof buf - 1 ? len : sizeof buf - 1;
            memcpy(buf, start, copy);
            buf[copy] = '\0';
            mkt_meta_trim(buf);
            mkt_meta_add_author(m, buf);
        }
        if (*p) p++;
    }
}

static size_t json_escape(char *dst, size_t cap, const char *src) {
    size_t used = 0;
    for (const unsigned char *p = (const unsigned char *)src; *p && used + 8 < cap; p++) {
        unsigned char c = *p;
        if (c == '"' || c == '\\') {
            dst[used++] = '\\';
            dst[used++] = (char)c;
        } else if (c == '\n') {
            dst[used++] = '\\';
            dst[used++] = 'n';
        } else if (c == '\r') {
            dst[used++] = '\\';
            dst[used++] = 'r';
        } else if (c == '\t') {
            dst[used++] = '\\';
            dst[used++] = 't';
        } else if (c < 0x20) {
            used += (size_t)snprintf(dst + used, cap - used, "\\u%04x", c);
        } else {
            dst[used++] = (char)c;
        }
    }
    dst[used] = '\0';
    return used;
}

void mkt_meta_raw_add(mkt_metadata *m, const char *key, const char *value) {
    if (!m || !key || !value || !value[0]) return;
    size_t cap = sizeof m->raw;
    size_t used = strlen(m->raw);
    /* Reserve room for the closing brace. */
    if (used + 2 >= cap) return;
    size_t room = cap - used - 2;
    int n = snprintf(m->raw + used, room, "%s\"%s\":\"",
                     used == 0 ? "{" : ",", key);
    if (n <= 0 || (size_t)n >= room) {
        m->raw[used] = '\0';
        return;
    }
    used += (size_t)n;
    size_t esc = json_escape(m->raw + used, cap - used - 2, value);
    used += esc;
    if (used + 3 >= cap) {
        /* Could not fit the value safely: drop the partial pair. */
        m->raw[used] = '\0';
        return;
    }
    m->raw[used++] = '"';
    m->raw[used] = '\0';
}

void mkt_meta_raw_finalize(mkt_metadata *m) {
    if (!m) return;
    size_t used = strlen(m->raw);
    if (used == 0) return;
    if (used + 1 < sizeof m->raw) {
        m->raw[used] = '}';
        m->raw[used + 1] = '\0';
    }
}
