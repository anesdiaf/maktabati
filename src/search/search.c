#include "search/search.h"

#include <stdio.h>
#include <string.h>

void mkt_book_query_clear(mkt_book_query *query) {
    if (!query) return;
    memset(query, 0, sizeof *query);
    query->format = -1;
    query->reading_status = MKT_READING_STATUS_ANY;
    query->progress = MKT_PROGRESS_ANY;
}

bool mkt_book_query_has_text(const mkt_book_query *query) {
    if (!query || query->text[0] == '\0') return false;
    mkt_search_token tokens[MKT_SEARCH_MAX_TOKENS];
    return mkt_search_tokenize(query->text, tokens, MKT_SEARCH_MAX_TOKENS) > 0;
}

bool mkt_book_query_has_filters(const mkt_book_query *query) {
    if (!query) return false;
    return query->category_id != 0 || query->author_id != 0 || query->publisher_id != 0 ||
           query->tag_id != 0 || query->collection_id != 0 || query->format >= 0 ||
           query->year != 0 || query->country[0] != '\0' ||
           query->reading_status != MKT_READING_STATUS_ANY ||
           query->progress != MKT_PROGRESS_ANY;
}

bool mkt_book_query_is_active(const mkt_book_query *query) {
    if (!query) return false;
    return mkt_book_query_has_text(query) || mkt_book_query_has_filters(query);
}

int mkt_book_query_filter_count(const mkt_book_query *query) {
    if (!query) return 0;
    int count = 0;
    if (query->category_id != 0) count++;
    if (query->author_id != 0) count++;
    if (query->publisher_id != 0) count++;
    if (query->tag_id != 0) count++;
    if (query->collection_id != 0) count++;
    if (query->format >= 0) count++;
    if (query->year != 0) count++;
    if (query->country[0] != '\0') count++;
    if (query->reading_status != MKT_READING_STATUS_ANY) count++;
    if (query->progress != MKT_PROGRESS_ANY) count++;
    return count;
}

/* Decode one UTF-8 code point. Malformed sequences advance one byte and return
 * the byte value so tokenizing is total for arbitrary input. */
static unsigned next_code_point(const char *s, size_t *at) {
    const unsigned char *p = (const unsigned char *)s + *at;
    unsigned c = p[0];
    size_t n = 1;
    if (c >= 0xC2 && c <= 0xDF && (p[1] & 0xC0) == 0x80) n = 2;
    else if (c >= 0xE0 && c <= 0xEF && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) n = 3;
    else if (c >= 0xF0 && c <= 0xF4 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 &&
             (p[3] & 0xC0) == 0x80) n = 4;
    if (n == 1) {
        *at += 1;
        return c;
    }
    unsigned cp = c & (n == 2 ? 0x1F : (n == 3 ? 0x0F : 0x07));
    for (size_t i = 1; i < n; i++) cp = (cp << 6) | (p[i] & 0x3F);
    *at += n;
    return cp;
}

static bool is_token_code_point(unsigned cp) {
    if (cp < 0x80) {
        return (cp >= '0' && cp <= '9') || (cp >= 'A' && cp <= 'Z') ||
               (cp >= 'a' && cp <= 'z');
    }
    /* Common punctuation and whitespace blocks separate tokens; other
     * non-ASCII characters (Arabic, Latin extended, CJK, digits, ...) are
     * token characters, matching the FTS5 unicode61 tokenizer closely. */
    if (cp == 0x00A0 || cp == 0x00A1 || cp == 0x00A7 || cp == 0x00AB ||
        cp == 0x00AD || cp == 0x00B6 || cp == 0x00B7 || cp == 0x00BB ||
        cp == 0x00BF || cp == 0x00D7 || cp == 0x00F7) return false;
    if (cp >= 0x060C && cp <= 0x060C) return false;
    if (cp >= 0x061B && cp <= 0x061F) return false;
    if (cp >= 0x066A && cp <= 0x066D) return false;
    if (cp >= 0x06D4 && cp <= 0x06D4) return false;
    if (cp >= 0x2000 && cp <= 0x206F) return false;
    if (cp >= 0x2E00 && cp <= 0x2E7F) return false;
    if (cp >= 0x3000 && cp <= 0x303F) return false;
    if (cp >= 0xFE00 && cp <= 0xFE0F) return false;
    if (cp >= 0xFEFF && cp <= 0xFEFF) return false;
    if (cp >= 0xFF00 && cp <= 0xFF0F) return false;
    if (cp >= 0xFF1A && cp <= 0xFF20) return false;
    if (cp >= 0xFF3B && cp <= 0xFF40) return false;
    if (cp >= 0xFF5B && cp <= 0xFF65) return false;
    return cp <= 0x10FFFF;
}

size_t mkt_search_tokenize(const char *text, mkt_search_token *tokens, size_t max_tokens) {
    if (!text || !tokens || max_tokens == 0) return 0;
    size_t count = 0;
    size_t at = 0;
    size_t len = strlen(text);
    while (at < len && count < max_tokens) {
        size_t token_start = at;
        size_t token_len = 0;
        while (at < len) {
            size_t before = at;
            unsigned cp = next_code_point(text, &at);
            if (!is_token_code_point(cp)) {
                at = before;
                break;
            }
            size_t bytes = at - before;
            /* Keep whole code points; stop before overflowing the token. */
            if (token_len + bytes + 1 > MKT_SEARCH_TOKEN_CAP) {
                at = before;
                /* Skip the rest of this word and drop the token whole: a
                 * partial token would search for the wrong thing. */
                while (at < len) {
                    size_t probe = at;
                    unsigned tail = next_code_point(text, &probe);
                    if (!is_token_code_point(tail)) break;
                    at = probe;
                }
                token_len = 0;
                break;
            }
            token_len += bytes;
        }
        if (token_len > 0) {
            memcpy(tokens[count].text, text + token_start, token_len);
            tokens[count].text[token_len] = '\0';
            count++;
        }
        if (at == token_start) {
            /* Current code point is a separator. */
            size_t skip = at;
            (void)next_code_point(text, &skip);
            at = skip;
        }
    }
    return count;
}

size_t mkt_search_utf8_length(const char *text) {
    if (!text) return 0;
    size_t count = 0;
    size_t at = 0;
    size_t len = strlen(text);
    while (at < len) {
        (void)next_code_point(text, &at);
        count++;
    }
    return count;
}

bool mkt_search_build_match(const char *text, char *out, size_t cap) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    mkt_search_token tokens[MKT_SEARCH_MAX_TOKENS];
    size_t count = mkt_search_tokenize(text, tokens, MKT_SEARCH_MAX_TOKENS);
    if (count == 0) return false;
    size_t used = 0;
    for (size_t i = 0; i < count; i++) {
        /* Tokens never contain quotes (ASCII punctuation separates tokens). */
        int n = snprintf(out + used, cap - used, "%s\"%s\"*", i > 0 ? " " : "", tokens[i].text);
        if (n < 0 || (size_t)n >= cap - used) {
            out[0] = '\0';
            return false;
        }
        used += (size_t)n;
    }
    return true;
}

bool mkt_search_trim(const char *text, char *out, size_t cap) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    if (!text) return true;
    const char *start = text;
    while (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n') start++;
    const char *end = start + strlen(start);
    while (end > start &&
           (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) {
        end--;
    }
    size_t len = (size_t)(end - start);
    if (len + 1 > cap) return false;
    memcpy(out, start, len);
    out[len] = '\0';
    return true;
}

bool mkt_search_like_escape(const char *text, char *out, size_t cap) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    if (!text) return true;
    size_t used = 0;
    for (const char *p = text; *p; p++) {
        if (*p == '\\' || *p == '%' || *p == '_') {
            if (used + 2 >= cap) return false;
            out[used++] = '\\';
        } else if (used + 1 >= cap) {
            return false;
        }
        out[used++] = *p;
    }
    out[used] = '\0';
    return true;
}

const char *mkt_reading_status_key(int reading_status) {
    switch (reading_status) {
    case MKT_READING_STATUS_MUST_READ: return "must_read";
    case MKT_READING_STATUS_WANT_TO_READ: return "want_to_read";
    case MKT_READING_STATUS_CURRENTLY_READING: return "currently_reading";
    case MKT_READING_STATUS_PAUSED: return "paused";
    case MKT_READING_STATUS_COMPLETED: return "completed";
    case MKT_READING_STATUS_DROPPED: return "dropped";
    default: return NULL;
    }
}
