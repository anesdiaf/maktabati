#ifndef MKT_STORAGE_REPO_SEARCH_H
#define MKT_STORAGE_REPO_SEARCH_H

#include "search/search.h"
#include "storage/db.h"
#include "storage/repo_books.h"

#include <stdbool.h>
#include <stddef.h>

/* How a search ran. Diagnostics for tests and logs; never shown raw to users. */
typedef enum mkt_search_method {
    MKT_SEARCH_METHOD_NONE = 0,     /* no text tokens: filters only (or everything) */
    MKT_SEARCH_METHOD_FTS5,         /* FTS5 MATCH with quoted prefix terms */
    MKT_SEARCH_METHOD_LIKE,         /* substring LIKE (short queries, see T13) */
    MKT_SEARCH_METHOD_LIKE_FALLBACK /* FTS5 was wanted but unavailable or failed */
} mkt_search_method;

typedef struct mkt_search_info {
    mkt_search_method method;
    bool used_fts;
    bool fallback_like;
} mkt_search_info;

/* One entry for a filter dropdown and its active chip. Years store the year in
 * both id and label; entities store their row id in id. */
typedef struct mkt_filter_option {
    long long id;
    char label[160];
    int count;
} mkt_filter_option;

typedef struct mkt_filter_option_list {
    mkt_filter_option *items;
    size_t count;
    size_t cap;
} mkt_filter_option_list;

typedef struct mkt_search_options {
    mkt_filter_option_list authors;
    mkt_filter_option_list publishers;
    mkt_filter_option_list tags;
    mkt_filter_option_list collections;
    mkt_filter_option_list years;
    mkt_filter_option_list countries;
} mkt_search_options;

void mkt_search_options_free(mkt_search_options *options);

/* Load the filter choices that have at least one visible book: authors,
 * publishers, tags, collections, publication years, and countries. */
mkt_error mkt_repo_search_options(mkt_db *db, mkt_search_options *out);

/* Run one combined search and filter query. With search text, results are in
 * relevance order (best match first); without text they are in file-name
 * order. All values are bound parameters. If FTS5 is unavailable or the FTS
 * query fails, the same text and filters run through the LIKE fallback. */
mkt_error mkt_repo_search_books(mkt_db *db, const mkt_book_query *query,
                                mkt_book_list *out, mkt_search_info *info);

#endif /* MKT_STORAGE_REPO_SEARCH_H */
