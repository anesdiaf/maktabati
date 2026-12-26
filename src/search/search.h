#ifndef MKT_SEARCH_SEARCH_H
#define MKT_SEARCH_SEARCH_H

#include <stdbool.h>
#include <stddef.h>

/* Search and filter query model shared by the library UI and the storage
 * search repository (T13). No SQL lives here. */

#define MKT_SEARCH_TEXT_CAP 256
#define MKT_SEARCH_COUNTRY_CAP 128
#define MKT_SEARCH_MAX_TOKENS 32
#define MKT_SEARCH_TOKEN_CAP 256 /* >= text cap: every token of a valid query fits */

typedef enum mkt_reading_status_filter {
    MKT_READING_STATUS_ANY = -1,
    MKT_READING_STATUS_UNSET = 0, /* no row or no status in reading_progress */
    MKT_READING_STATUS_MUST_READ = 1,
    MKT_READING_STATUS_WANT_TO_READ = 2,
    MKT_READING_STATUS_CURRENTLY_READING = 3,
    MKT_READING_STATUS_PAUSED = 4,
    MKT_READING_STATUS_COMPLETED = 5,
    MKT_READING_STATUS_DROPPED = 6,
    MKT_READING_STATUS_COUNT = 7
} mkt_reading_status_filter;

typedef enum mkt_progress_filter {
    MKT_PROGRESS_ANY = -1,
    MKT_PROGRESS_NOT_STARTED = 0,
    MKT_PROGRESS_IN_PROGRESS = 1,
    MKT_PROGRESS_COMPLETE = 2,
    MKT_PROGRESS_COUNT = 3
} mkt_progress_filter;

typedef struct mkt_search_token {
    char text[MKT_SEARCH_TOKEN_CAP];
} mkt_search_token;

/* All active search text and filters for the library view. Defaults select
 * everything. Use mkt_book_query_clear to reset. */
typedef struct mkt_book_query {
    char text[MKT_SEARCH_TEXT_CAP]; /* free text; may be empty */
    long long category_id;          /* 0 any, -1 uncategorized, >0 category id */
    long long author_id;            /* 0 any */
    long long publisher_id;         /* 0 any */
    long long tag_id;               /* 0 any */
    long long collection_id;        /* 0 any */
    int format;                     /* -1 any, else 0 pdf, 1 doc, 2 docx, 3 epub */
    int year;                       /* 0 any, else exact publication year */
    char country[MKT_SEARCH_COUNTRY_CAP]; /* "" any, else exact country */
    int reading_status;             /* mkt_reading_status_filter */
    int progress;                   /* mkt_progress_filter */
} mkt_book_query;

void mkt_book_query_clear(mkt_book_query *query);

/* True when the text has at least one searchable token. */
bool mkt_book_query_has_text(const mkt_book_query *query);
/* True when any filter (not text) is active. */
bool mkt_book_query_has_filters(const mkt_book_query *query);
/* True when text or any filter restricts the library view. */
bool mkt_book_query_is_active(const mkt_book_query *query);
/* Number of active filters; text is not counted. */
int mkt_book_query_filter_count(const mkt_book_query *query);

/* Split free text into search tokens. ASCII letters/digits and Unicode
 * letters (UTF-8) form tokens; whitespace, ASCII and common Unicode
 * punctuation separate tokens. Returns the number of tokens stored (never
 * more than max_tokens). */
size_t mkt_search_tokenize(const char *text, mkt_search_token *tokens, size_t max_tokens);

/* Number of Unicode code points in a UTF-8 string (malformed bytes count as
 * one each). */
size_t mkt_search_utf8_length(const char *text);

/* Build the FTS5 MATCH expression for the query text: every token is a quoted
 * prefix term ("word"*), so user punctuation can never break FTS syntax.
 * Returns false when the text contains no tokens or the result does not fit
 * in cap. */
bool mkt_search_build_match(const char *text, char *out, size_t cap);

/* Copy text with leading/trailing ASCII whitespace removed. Returns false
 * when the trimmed text does not fit in out. */
bool mkt_search_trim(const char *text, char *out, size_t cap);

/* Escape LIKE wildcards (%, _) and the escape character (\) with a leading
 * backslash. Use with ESCAPE '\'. Returns false when the result does not fit
 * in out. */
bool mkt_search_like_escape(const char *text, char *out, size_t cap);

/* Map a reading status filter to the stored reading_progress.status value.
 * Returns NULL for ANY and UNSET. */
const char *mkt_reading_status_key(int reading_status);

#endif /* MKT_SEARCH_SEARCH_H */
