#include "platform/data_dir.h"
#include "search/search.h"
#include "storage/db.h"
#include "storage/migrate.h"
#include "storage/repo_books.h"
#include "storage/repo_search.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int g_failures = 0;

static void check(int cond, const char *what) {
    if (!cond) {
        printf("FAIL: %s\n", what);
        g_failures++;
    }
}

static int exec_sql(mkt_db *db, const char *sql) {
    mkt_error err = mkt_db_exec(db, sql);
    if (err != MKT_OK) printf("    sqlite error: %s\n", mkt_db_errmsg(db));
    return err == MKT_OK;
}

static int query_int(mkt_db *db, const char *sql, int *out) {
    sqlite3_stmt *stmt = NULL;
    if (mkt_db_prepare(db, sql, &stmt) != MKT_OK) return 0;
    int ok = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        *out = sqlite3_column_int(stmt, 0);
        ok = 1;
    }
    sqlite3_finalize(stmt);
    return ok;
}

static void remove_db_files(const char *path) {
    char side[512];
    remove(path);
    snprintf(side, sizeof side, "%s-wal", path);
    remove(side);
    snprintf(side, sizeof side, "%s-shm", path);
    remove(side);
}

static int has_id(const mkt_book_list *list, long long id) {
    for (size_t i = 0; i < list->count; i++) {
        if (list->items[i].id == id) return 1;
    }
    return 0;
}

/* Check that list holds exactly the expected ids, in any order. */
static void check_ids(const mkt_book_list *list, const long long *ids, size_t count,
                      const char *what) {
    int ok = list->count == count;
    for (size_t i = 0; ok && i < count; i++) {
        if (!has_id(list, ids[i])) ok = 0;
    }
    if (!ok) {
        printf("    %s: expected %d results, got %d:", what, (int)count, (int)list->count);
        for (size_t i = 0; i < list->count && i < 10; i++) {
            printf(" %lld", list->items[i].id);
        }
        printf("\n");
    }
    check(ok, what);
}

static void run_search(mkt_db *db, mkt_book_query *q, mkt_book_list *out,
                       mkt_search_info *info, const char *what) {
    mkt_error err = mkt_repo_search_books(db, q, out, info);
    if (err != MKT_OK) printf("    search failed: %s (%s)\n", what, mkt_error_name(err));
    check(err == MKT_OK, what);
}

static void set_text(mkt_book_query *q, const char *text) {
    snprintf(q->text, sizeof q->text, "%s", text ? text : "");
}

/* ------------------------------------------------------------------------ */
/* Unit tests for the query model and tokenizer                             */
/* ------------------------------------------------------------------------ */

static void test_query_helpers(void) {
    mkt_book_query q;
    mkt_book_query_clear(&q);
    check(q.text[0] == '\0' && q.category_id == 0 && q.author_id == 0 &&
          q.publisher_id == 0 && q.tag_id == 0 && q.collection_id == 0 &&
          q.format == -1 && q.year == 0 && q.country[0] == '\0' &&
          q.reading_status == MKT_READING_STATUS_ANY && q.progress == MKT_PROGRESS_ANY,
          "clear sets every field to its any-value");
    check(!mkt_book_query_has_text(&q) && !mkt_book_query_has_filters(&q) &&
          !mkt_book_query_is_active(&q) && mkt_book_query_filter_count(&q) == 0,
          "cleared query selects everything");

    set_text(&q, "   ,.!?  ");
    check(!mkt_book_query_has_text(&q) && !mkt_book_query_is_active(&q),
          "punctuation and spaces are not search text");

    set_text(&q, "Clean code");
    check(mkt_book_query_has_text(&q) && mkt_book_query_is_active(&q) &&
          mkt_book_query_filter_count(&q) == 0,
          "search text is active text but not a filter");

    q.author_id = 3;
    q.format = 2;
    q.year = 2001;
    q.country[0] = 'X';
    q.country[1] = '\0';
    q.reading_status = MKT_READING_STATUS_COMPLETED;
    q.progress = MKT_PROGRESS_COMPLETE;
    check(mkt_book_query_has_filters(&q) && mkt_book_query_filter_count(&q) == 6,
          "filter count counts every active filter and not the text");
    mkt_book_query_clear(&q);
    check(q.format == -1 && q.progress == MKT_PROGRESS_ANY,
          "clear resets filters after use");

    /* Tokenizer: punctuation, whitespace, Unicode, and malformed bytes. */
    mkt_search_token tokens[MKT_SEARCH_MAX_TOKENS];
    size_t n = mkt_search_tokenize("Clean, code! (2nd) -- clean_code", tokens,
                                   MKT_SEARCH_MAX_TOKENS);
    check(n == 5 && strcmp(tokens[0].text, "Clean") == 0 &&
          strcmp(tokens[1].text, "code") == 0 && strcmp(tokens[2].text, "2nd") == 0 &&
          strcmp(tokens[3].text, "clean") == 0 && strcmp(tokens[4].text, "code") == 0,
          "ASCII punctuation splits tokens");
    n = mkt_search_tokenize("مكتبة رقمية، تجريبي", tokens, MKT_SEARCH_MAX_TOKENS);
    check(n == 3 && strcmp(tokens[0].text, "مكتبة") == 0 &&
          strcmp(tokens[1].text, "رقمية") == 0 &&
          strcmp(tokens[2].text, "تجريبي") == 0,
          "Arabic letters are token characters and Arabic punctuation separates");
    n = mkt_search_tokenize("l'été naïve", tokens, MKT_SEARCH_MAX_TOKENS);
    check(n == 3 && strcmp(tokens[0].text, "l") == 0 &&
          strcmp(tokens[1].text, "été") == 0 && strcmp(tokens[2].text, "naïve") == 0,
          "Latin extended letters are token characters");
    n = mkt_search_tokenize("\xFF\xFE bad\x80", tokens, MKT_SEARCH_MAX_TOKENS);
    check(n == 2 && strncmp(tokens[1].text, "bad", 3) == 0,
          "malformed UTF-8 bytes are tokenized without crashing");
    n = mkt_search_tokenize("one two three", tokens, 2);
    check(n == 2 && strcmp(tokens[0].text, "one") == 0 &&
          strcmp(tokens[1].text, "two") == 0,
          "tokenize respects the max token count");

    char long_word[MKT_SEARCH_TOKEN_CAP + 32];
    memset(long_word, 'a', sizeof long_word - 1);
    long_word[sizeof long_word - 1] = '\0';
    char long_text[MKT_SEARCH_TOKEN_CAP + 64];
    snprintf(long_text, sizeof long_text, "%s ok", long_word);
    n = mkt_search_tokenize(long_text, tokens, MKT_SEARCH_MAX_TOKENS);
    check(n == 1 && strcmp(tokens[0].text, "ok") == 0,
          "an over-long token is dropped whole and later tokens survive");

    check(mkt_search_utf8_length("abc") == 3 && mkt_search_utf8_length("كتاب") == 4 &&
          mkt_search_utf8_length("") == 0 && mkt_search_utf8_length(NULL) == 0,
          "utf8 length counts code points");

    /* MATCH builder: quoted prefix terms, safe with user punctuation. */
    char match[1200];
    check(mkt_search_build_match("Clean, code! (2nd)", match, sizeof match) &&
          strcmp(match, "\"Clean\"* \"code\"* \"2nd\"*") == 0,
          "match expression quotes every token as a prefix term");
    check(!mkt_search_build_match("  ,.! ", match, sizeof match) && match[0] == '\0',
          "match expression is empty without tokens");
    check(!mkt_search_build_match("alpha beta gamma", match, 8) && match[0] == '\0',
          "match expression fails cleanly when it does not fit");
    check(mkt_search_build_match("a\" OR b*", match, sizeof match),
          "quotes and operators in user text are tokenized");
    check(strcmp(match, "\"a\"* \"OR\"* \"b\"*") == 0,
          "operator words are quoted as literal prefix terms");

    /* Trim and LIKE escaping. */
    char trimmed[32];
    check(mkt_search_trim("  hello world \t", trimmed, sizeof trimmed) &&
          strcmp(trimmed, "hello world") == 0,
          "trim removes leading and trailing whitespace");
    check(!mkt_search_trim("abcdef", trimmed, 4), "trim reports overflow");
    char escaped[64];
    check(mkt_search_like_escape("50%_a\\b", escaped, sizeof escaped) &&
          strcmp(escaped, "50\\%\\_a\\\\b") == 0,
          "like escape protects %, _, and backslash");
    check(!mkt_search_like_escape("abc", escaped, 2), "like escape reports overflow");

    check(strcmp(mkt_reading_status_key(MKT_READING_STATUS_MUST_READ), "must_read") == 0 &&
          strcmp(mkt_reading_status_key(MKT_READING_STATUS_COMPLETED), "completed") == 0 &&
          mkt_reading_status_key(MKT_READING_STATUS_UNSET) == NULL &&
          mkt_reading_status_key(MKT_READING_STATUS_ANY) == NULL,
          "reading status maps to its stored key");
}

/* ------------------------------------------------------------------------ */
/* Seed data for repository tests                                           */
/* ------------------------------------------------------------------------ */

static int seed_library(mkt_db *db) {
    static const char sql[] =
        "INSERT INTO categories(id, name, rel_path, rel_path_key) VALUES "
        " (1, 'Fiction', 'Fiction', 'fiction'),"
        " (2, 'Science', 'Science', 'science');"
        "INSERT INTO publishers(id, name, name_key) VALUES "
        " (1, 'Prentice Hall', 'prentice hall'),"
        " (2, 'دار النشر', 'دار النشر'),"
        " (3, 'MIT Press', 'mit press');"
        "INSERT INTO authors(id, name, name_key) VALUES "
        " (1, 'Robert Martin', 'robert martin'),"
        " (2, 'أنس ضياف', 'أنس ضياف'),"
        " (3, 'Ian Goodfellow', 'ian goodfellow'),"
        " (4, 'Yoshua Bengio', 'yoshua bengio');"
        "INSERT INTO books(id, category_id, filename, rel_path, rel_path_key, format,"
        "  title, title_key, publisher_id, pub_year, country, identifiers, description, hidden)"
        " VALUES"
        " (1, 1, 'clean-code.pdf', 'Fiction/clean-code.pdf', 'fiction/clean-code.pdf',"
        "  'pdf', 'Clean Code', 'clean code', 1, 2008, 'United States',"
        "  'ISBN 9780132350884', 'A handbook of agile software craftsmanship.', 0),"
        " (2, 2, 'arabic-book.epub', 'Science/arabic-book.epub',"
        "  'science/arabic-book.epub', 'epub', 'كتاب تجريبي', 'كتاب تجريبي', 2, 2015,"
        "  'Algeria', 'ISBN-AR-1', 'مكتبة رقمية للكتب', 0),"
        " (3, 1, 'deep-learning.docx', 'Fiction/deep-learning.docx',"
        "  'fiction/deep-learning.docx', 'docx', 'Deep Learning', 'deep learning', 3,"
        "  2016, 'Canada', 'DOI-10-5555',"
        "  'Neural networks and representation learning', 0),"
        " (4, NULL, 'clean-architecture.epub', 'clean-architecture.epub',"
        "  'clean-architecture.epub', 'epub', 'Clean Architecture', 'clean architecture',"
        "  1, 2017, 'United States', 'ISBN-4', 'Software structure and design', 0),"
        " (5, 2, 'old-notes.doc', 'Science/old-notes.doc', 'science/old-notes.doc', 'doc',"
        "  'Old Notes on Algorithms', 'old notes on algorithms', 2, 1990, 'Egypt', NULL,"
        "  NULL, 0),"
        " (6, 1, 'hidden.pdf', 'Fiction/hidden.pdf', 'fiction/hidden.pdf', 'pdf',"
        "  'Hidden Gem', 'hidden gem', 1, 2021, 'United States', NULL,"
        "  'must not appear', 1),"
        " (7, 1, 'software-design.pdf', 'Fiction/software-design.pdf',"
        "  'fiction/software-design.pdf', 'pdf', 'Software Design', 'software design',"
        "  3, 2019, 'United States', 'ISBN-7', 'An architecture story', 0);"
        "INSERT INTO book_authors(book_id, author_id, position) VALUES "
        " (1, 1, 0), (2, 2, 0), (3, 3, 0), (3, 4, 1), (4, 1, 0), (7, 3, 0);"
        "INSERT INTO tags(id, name, name_key) VALUES "
        " (1, 'software', 'software'),"
        " (2, 'machine learning', 'machine learning'),"
        " (3, 'برمجة', 'برمجة');"
        "INSERT INTO book_tags(book_id, tag_id) VALUES "
        " (1, 1), (2, 3), (3, 2), (4, 1), (7, 1);"
        "INSERT INTO collections(id, name, name_key) VALUES "
        " (1, 'Reading Group', 'reading group'), (2, 'Favorites', 'favorites');"
        "INSERT INTO collection_books(collection_id, book_id) VALUES "
        " (2, 1), (1, 2), (1, 3), (2, 4), (2, 7);"
        "INSERT INTO reading_progress(book_id, status, percent) VALUES "
        " (1, 'currently_reading', 40), (3, 'completed', 100),"
        " (4, 'want_to_read', 0), (5, 'paused', 10);";
    return exec_sql(db, sql);
}

/* ------------------------------------------------------------------------ */
/* Text search: fields, partial matching, Unicode, ranking, punctuation     */
/* ------------------------------------------------------------------------ */

static void test_text_search(mkt_db *db) {
    mkt_book_query q;
    mkt_book_list out;
    mkt_search_info info;

    /* Empty query returns every visible book in filename order. */
    mkt_book_query_clear(&q);
    run_search(db, &q, &out, &info, "empty query runs");
    check(out.count == 6 && info.method == MKT_SEARCH_METHOD_NONE && !info.used_fts,
          "empty query returns all visible books");
    check(out.count == 6 && strcmp(out.items[0].filename, "arabic-book.epub") == 0 &&
          strcmp(out.items[5].filename, "software-design.pdf") == 0,
          "empty query orders by file name and excludes hidden books");
    mkt_book_list_free(&out);

    /* Title, filename, author, publisher, tag, category, collection,
     * description, identifiers, year, and country are all searchable. */
    const long long id1[] = { 1 };
    const long long id2[] = { 2 };
    const long long id3[] = { 3 };
    const long long id5[] = { 5 };
    const long long id14[] = { 1, 4 };
    const long long id47[] = { 4, 7 };
    const long long id23[] = { 2, 3 };
    const long long id37[] = { 3, 7 };
    const long long id137[] = { 1, 3, 7 };

    set_text(&q, "clean");
    run_search(db, &q, &out, &info, "search clean");
    check(info.method == MKT_SEARCH_METHOD_FTS5 && info.used_fts && !info.fallback_like,
          "normal queries use FTS5");
    check_ids(&out, id14, 2, "title prefix finds both clean books");
    mkt_book_list_free(&out);

    set_text(&q, "clean code");
    run_search(db, &q, &out, &info, "search clean code");
    check_ids(&out, id1, 1, "multiple tokens must all match");
    mkt_book_list_free(&out);

    set_text(&q, "deep-learning");
    run_search(db, &q, &out, &info, "search deep-learning");
    check_ids(&out, id3, 1, "punctuation splits tokens that match title and filename");
    mkt_book_list_free(&out);

    set_text(&q, "robert");
    run_search(db, &q, &out, &info, "search author");
    check_ids(&out, id14, 2, "author name is searchable");
    mkt_book_list_free(&out);

    set_text(&q, "Prentice");
    run_search(db, &q, &out, &info, "search publisher");
    check_ids(&out, id14, 2, "publisher name is searchable");
    mkt_book_list_free(&out);

    set_text(&q, "machine learning");
    run_search(db, &q, &out, &info, "search tag");
    check_ids(&out, id3, 1, "tag name is searchable");
    mkt_book_list_free(&out);

    set_text(&q, "Fiction");
    run_search(db, &q, &out, &info, "search category");
    check_ids(&out, id137, 3, "category path is searchable and hidden books stay hidden");
    mkt_book_list_free(&out);

    set_text(&q, "Reading Group");
    run_search(db, &q, &out, &info, "search collection");
    check_ids(&out, id23, 2, "collection name is searchable");
    mkt_book_list_free(&out);

    set_text(&q, "handbook");
    run_search(db, &q, &out, &info, "search description");
    check_ids(&out, id1, 1, "description text is searchable");
    mkt_book_list_free(&out);

    set_text(&q, "ISBN 9780132350884");
    run_search(db, &q, &out, &info, "search identifiers");
    check_ids(&out, id1, 1, "identifiers are searchable");
    mkt_book_list_free(&out);

    set_text(&q, "2008");
    run_search(db, &q, &out, &info, "search year as text");
    check_ids(&out, id1, 1, "publication year is searchable as text");
    mkt_book_list_free(&out);

    set_text(&q, "algeria");
    run_search(db, &q, &out, &info, "search country lowercase");
    check_ids(&out, id2, 1, "country is searchable case-insensitively");
    mkt_book_list_free(&out);

    /* Unicode: Arabic title, description, author, and tag. */
    set_text(&q, "كتاب");
    run_search(db, &q, &out, &info, "search Arabic title");
    check_ids(&out, id2, 1, "Arabic title is searchable");
    mkt_book_list_free(&out);

    set_text(&q, "مكتبة");
    run_search(db, &q, &out, &info, "search Arabic description");
    check_ids(&out, id2, 1, "Arabic description is searchable");
    mkt_book_list_free(&out);

    set_text(&q, "أنس");
    run_search(db, &q, &out, &info, "search Arabic author");
    check_ids(&out, id2, 1, "Arabic author is searchable");
    mkt_book_list_free(&out);

    set_text(&q, "برمجة");
    run_search(db, &q, &out, &info, "search Arabic tag");
    check_ids(&out, id2, 1, "Arabic tag is searchable");
    mkt_book_list_free(&out);

    /* Punctuation and operator characters never break the query. */
    set_text(&q, "clean-code!!");
    run_search(db, &q, &out, &info, "search with punctuation");
    check_ids(&out, id1, 1, "user punctuation is stripped safely");
    mkt_book_list_free(&out);

    set_text(&q, "\" OR 1=1; -- %");
    run_search(db, &q, &out, &info, "search with SQL-like punctuation");
    check(out.count <= 6, "punctuation-heavy input is treated as text, not SQL");
    mkt_book_list_free(&out);

    set_text(&q, "%%%");
    run_search(db, &q, &out, &info, "punctuation-only query");
    check(out.count == 6 && info.method == MKT_SEARCH_METHOD_NONE,
          "punctuation-only text is an empty query");
    mkt_book_list_free(&out);

    /* Short queries (1-2 characters) use substring LIKE. */
    set_text(&q, "OL");
    run_search(db, &q, &out, &info, "short query");
    check(info.method == MKT_SEARCH_METHOD_LIKE && !info.fallback_like,
          "a two-character query uses LIKE");
    check_ids(&out, id5, 1, "short query matches a title substring case-insensitively");
    mkt_book_list_free(&out);

    /* Ranking: title matches rank above description matches. */
    set_text(&q, "architecture");
    run_search(db, &q, &out, &info, "search architecture");
    check_ids(&out, id47, 2, "architecture matches title and description books");
    check(out.count == 2 && out.items[0].id == 4,
          "a title match ranks above a description match");
    mkt_book_list_free(&out);

    /* Result rows carry the expected display fields. */
    set_text(&q, "clean code");
    run_search(db, &q, &out, &info, "search result fields");
    check(out.count == 1 && strcmp(out.items[0].title, "Clean Code") == 0 &&
          strcmp(out.items[0].author, "Robert Martin") == 0 &&
          strcmp(out.items[0].publisher, "Prentice Hall") == 0 &&
          out.items[0].pub_year == 2008 && out.items[0].category_id == 1 &&
          strcmp(out.items[0].format, "pdf") == 0,
          "result rows include title, author, publisher, year, and category");
    mkt_book_list_free(&out);

    (void)id2; (void)id3; (void)id37; (void)id5;
}

/* ------------------------------------------------------------------------ */
/* Combined filters                                                         */
/* ------------------------------------------------------------------------ */

static void test_filters(mkt_db *db) {
    mkt_book_query q;
    mkt_book_list out;
    mkt_search_info info;

    const long long id1[] = { 1 };
    const long long id4[] = { 4 };
    const long long id5[] = { 5 };
    const long long id2[] = { 2 };
    const long long id3[] = { 3 };
    const long long id14[] = { 1, 4 };
    const long long id24[] = { 2, 4 };
    const long long id27[] = { 2, 7 };
    const long long id247[] = { 2, 4, 7 };
    const long long id15[] = { 1, 5 };
    const long long id17[] = { 1, 7 };
    const long long id137[] = { 1, 3, 7 };
    const long long id147[] = { 1, 4, 7 };

    mkt_book_query_clear(&q);
    q.category_id = 1;
    run_search(db, &q, &out, &info, "category filter");
    check_ids(&out, id137, 3, "category filter selects the folder's books");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    q.category_id = -1;
    run_search(db, &q, &out, &info, "uncategorized filter");
    check_ids(&out, id4, 1, "category -1 selects uncategorized books");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    q.author_id = 1;
    run_search(db, &q, &out, &info, "author filter");
    check_ids(&out, id14, 2, "author filter selects that author's books");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    q.publisher_id = 1;
    run_search(db, &q, &out, &info, "publisher filter");
    check_ids(&out, id14, 2, "publisher filter excludes hidden books");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    q.tag_id = 1;
    run_search(db, &q, &out, &info, "tag filter");
    check_ids(&out, id147, 3, "tag filter selects tagged books");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    q.collection_id = 2;
    run_search(db, &q, &out, &info, "collection filter");
    check_ids(&out, id147, 3, "collection filter selects collected books");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    q.format = 2;
    run_search(db, &q, &out, &info, "docx format filter");
    check_ids(&out, id3, 1, "format filter selects docx");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    q.format = 3;
    run_search(db, &q, &out, &info, "epub format filter");
    check_ids(&out, id24, 2, "format filter selects epub");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    q.year = 2016;
    run_search(db, &q, &out, &info, "year filter");
    check_ids(&out, id3, 1, "year filter selects the exact publication year");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    snprintf(q.country, sizeof q.country, "algeria");
    run_search(db, &q, &out, &info, "country filter lowercase");
    check_ids(&out, id2, 1, "country filter is case-insensitive");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    q.reading_status = MKT_READING_STATUS_UNSET;
    run_search(db, &q, &out, &info, "reading status unset filter");
    check_ids(&out, id27, 2, "unset reading status selects books without a status");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    q.reading_status = MKT_READING_STATUS_CURRENTLY_READING;
    run_search(db, &q, &out, &info, "currently reading filter");
    check_ids(&out, id1, 1, "reading status selects the matching status");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    q.progress = MKT_PROGRESS_COMPLETE;
    run_search(db, &q, &out, &info, "progress complete filter");
    check_ids(&out, id3, 1, "complete progress uses completed status or 100 percent");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    q.progress = MKT_PROGRESS_IN_PROGRESS;
    run_search(db, &q, &out, &info, "progress in-progress filter");
    check_ids(&out, id15, 2, "in-progress progress selects partly read books");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    q.progress = MKT_PROGRESS_NOT_STARTED;
    run_search(db, &q, &out, &info, "progress not-started filter");
    check_ids(&out, id247, 3, "not-started progress selects unread and unopened books");
    mkt_book_list_free(&out);

    /* Combined text and filters. */
    mkt_book_query_clear(&q);
    set_text(&q, "clean");
    q.format = 3;
    run_search(db, &q, &out, &info, "text plus format filter");
    check_ids(&out, id4, 1, "search text combines with format filter");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    set_text(&q, "clean");
    q.category_id = 1;
    run_search(db, &q, &out, &info, "text plus category filter");
    check_ids(&out, id1, 1, "search text combines with category filter");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    set_text(&q, "software");
    q.format = 0;
    run_search(db, &q, &out, &info, "text plus tag plus format");
    check_ids(&out, id17, 2, "tag text combines with format filter");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    q.tag_id = 1;
    q.author_id = 1;
    q.category_id = -1;
    run_search(db, &q, &out, &info, "three combined filters");
    check_ids(&out, id4, 1, "multiple filters combine with AND");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    q.author_id = 1;
    q.format = 3;
    q.year = 2017;
    q.country[0] = 'U';
    snprintf(q.country, sizeof q.country, "United States");
    q.reading_status = MKT_READING_STATUS_WANT_TO_READ;
    q.progress = MKT_PROGRESS_NOT_STARTED;
    run_search(db, &q, &out, &info, "five combined filters");
    check_ids(&out, id4, 1, "five active filters still select the right book");
    mkt_book_list_free(&out);

    /* No match: valid query returns an empty list, not an error. */
    mkt_book_query_clear(&q);
    set_text(&q, "zzzz-not-present");
    run_search(db, &q, &out, &info, "unmatched query");
    check(out.count == 0 && info.method == MKT_SEARCH_METHOD_FTS5,
          "unmatched query returns no results with no error");
    mkt_book_list_free(&out);

    mkt_book_query_clear(&q);
    q.tag_id = 9999;
    run_search(db, &q, &out, &info, "unknown filter id");
    check(out.count == 0, "unknown filter value returns no results");
    mkt_book_list_free(&out);

    /* Invalid query values are rejected before SQL runs. */
    mkt_book_query bad;
    mkt_book_query_clear(&bad);
    bad.format = 4;
    check(mkt_repo_search_books(db, &bad, &out, &info) == MKT_ERR_IO,
          "invalid format value is rejected");
    mkt_book_query_clear(&bad);
    bad.year = 10000;
    check(mkt_repo_search_books(db, &bad, &out, &info) == MKT_ERR_IO,
          "invalid year value is rejected");
    mkt_book_query_clear(&bad);
    bad.category_id = -2;
    check(mkt_repo_search_books(db, &bad, &out, &info) == MKT_ERR_IO,
          "invalid category value is rejected");
    mkt_book_query_clear(&bad);
    bad.reading_status = 99;
    check(mkt_repo_search_books(db, &bad, &out, &info) == MKT_ERR_IO,
          "invalid reading status value is rejected");
    mkt_book_query_clear(&bad);
    bad.progress = 9;
    check(mkt_repo_search_books(db, &bad, &out, &info) == MKT_ERR_IO,
          "invalid progress value is rejected");
    mkt_book_query_clear(&bad);
    memset(bad.text, 'a', sizeof bad.text);
    check(mkt_repo_search_books(db, &bad, &out, &info) == MKT_ERR_IO,
          "unterminated text buffer is rejected");
    mkt_book_query_clear(&bad);
    memset(bad.country, 'a', sizeof bad.country);
    check(mkt_repo_search_books(db, &bad, &out, &info) == MKT_ERR_IO,
          "unterminated country buffer is rejected");
    check(mkt_repo_search_books(NULL, &bad, &out, &info) == MKT_ERR_IO,
          "null database is rejected");
    check(mkt_repo_search_books(db, NULL, &out, &info) == MKT_ERR_IO,
          "null query is rejected");

    (void)id5; (void)id14; (void)id137;
}

/* ------------------------------------------------------------------------ */
/* Filter option lists                                                      */
/* ------------------------------------------------------------------------ */

static void test_options(mkt_db *db) {
    mkt_search_options options;
    check(mkt_repo_search_options(db, &options) == MKT_OK, "filter options load");
    check(options.authors.count == 4, "filter options list every used author");
    check(options.publishers.count == 3, "filter options list every used publisher");
    check(options.tags.count == 3, "filter options list every used tag");
    check(options.collections.count == 2, "filter options list every used collection");
    check(options.years.count == 6, "filter options list distinct visible years only");
    check(options.years.count == 6 && options.years.items[0].id == 1990 &&
          options.years.items[5].id == 2019,
          "year options are sorted ascending and exclude hidden books");
    check(options.countries.count == 4, "filter options list distinct countries");
    check(options.countries.count == 4 &&
          strcmp(options.countries.items[0].label, "Algeria") == 0 &&
          strcmp(options.countries.items[3].label, "United States") == 0,
          "country options are sorted by name");
    check(options.authors.count == 4 &&
          strcmp(options.authors.items[options.authors.count - 1].label, "أنس ضياف") == 0,
          "author options include Unicode names");
    mkt_search_options_free(&options);
    check(options.authors.items == NULL && options.authors.count == 0 &&
          options.countries.items == NULL,
          "filter option free clears every list");
}

/* ------------------------------------------------------------------------ */
/* FTS index maintenance by triggers                                        */
/* ------------------------------------------------------------------------ */

static void test_index_sync(mkt_db *db) {
    mkt_book_query q;
    mkt_book_list out;
    mkt_search_info info;
    const long long id8[] = { 8 };

    check(exec_sql(db,
        "INSERT INTO books(id, category_id, filename, rel_path, rel_path_key, format,"
        " title, title_key, publisher_id) VALUES"
        " (8, 1, 'fresh.epub', 'Fiction/fresh.epub', 'fiction/fresh.epub', 'epub',"
        " 'Quixotic Indexed Book', 'quixotic indexed book', 3);"
        "INSERT INTO authors(id, name, name_key) VALUES (20, 'Unique Author', 'unique author');"
        "INSERT INTO book_authors(book_id, author_id, position) VALUES (8, 20, 0);"
        "INSERT INTO tags(id, name, name_key) VALUES (20, 'Distinct Tag', 'distinct tag');"
        "INSERT INTO book_tags(book_id, tag_id) VALUES (8, 20);"
        "INSERT INTO collections(id, name, name_key) VALUES"
        " (20, 'Notable Collection', 'notable collection');"
        "INSERT INTO collection_books(collection_id, book_id) VALUES (20, 8);"),
        "insert book 8 with new linked entities");

    mkt_book_query_clear(&q);
    set_text(&q, "Quixotic");
    run_search(db, &q, &out, &info, "search new book title");
    check_ids(&out, id8, 1, "a new book is indexed by its title");
    mkt_book_list_free(&out);

    set_text(&q, "Unique Author");
    run_search(db, &q, &out, &info, "search new author");
    check_ids(&out, id8, 1, "a new author link reindexes its book");
    mkt_book_list_free(&out);

    set_text(&q, "Distinct Tag");
    run_search(db, &q, &out, &info, "search new tag");
    check_ids(&out, id8, 1, "a new tag link reindexes its book");
    mkt_book_list_free(&out);

    set_text(&q, "Notable Collection");
    run_search(db, &q, &out, &info, "search new collection");
    check_ids(&out, id8, 1, "a new collection link reindexes its book");
    mkt_book_list_free(&out);

    /* Edited title replaces the old index entry. */
    check(exec_sql(db,
        "UPDATE books SET title = 'Renamed Index', title_key = 'renamed index' WHERE id = 8;"),
        "rename book 8");
    set_text(&q, "Quixotic");
    run_search(db, &q, &out, &info, "old title after rename");
    check(out.count == 0, "an edited title removes the old term from the index");
    mkt_book_list_free(&out);
    set_text(&q, "Renamed");
    run_search(db, &q, &out, &info, "new title after rename");
    check_ids(&out, id8, 1, "an edited title adds the new term to the index");
    mkt_book_list_free(&out);

    /* Renamed entities reindex their books. */
    check(exec_sql(db, "UPDATE authors SET name = 'Changed Author',"
                       " name_key = 'changed author' WHERE id = 20;"),
          "rename author");
    set_text(&q, "Unique Author");
    run_search(db, &q, &out, &info, "old author name");
    check(out.count == 0, "author rename removes the old author term");
    mkt_book_list_free(&out);
    set_text(&q, "Changed");
    run_search(db, &q, &out, &info, "new author name");
    check_ids(&out, id8, 1, "author rename indexes the new author term");
    mkt_book_list_free(&out);

    check(exec_sql(db, "UPDATE tags SET name = 'Changed Tag',"
                       " name_key = 'changed tag' WHERE id = 20;"),
          "rename tag");
    set_text(&q, "Distinct Tag");
    run_search(db, &q, &out, &info, "old tag name");
    check(out.count == 0, "tag rename removes the old tag term");
    mkt_book_list_free(&out);
    set_text(&q, "Changed Tag");
    run_search(db, &q, &out, &info, "new tag name");
    check_ids(&out, id8, 1, "tag rename indexes the new tag term");
    mkt_book_list_free(&out);

    check(exec_sql(db, "UPDATE publishers SET name = 'Changed Press',"
                       " name_key = 'changed press' WHERE id = 3;"),
          "rename publisher");
    set_text(&q, "Changed Press");
    run_search(db, &q, &out, &info, "new publisher name");
    check(out.count == 3 && has_id(&out, 8) && has_id(&out, 3) && has_id(&out, 7),
          "publisher rename reindexes every book with that publisher");
    mkt_book_list_free(&out);

    check(exec_sql(db, "UPDATE categories SET name = 'Changed Folder',"
                       " rel_path = 'Changed Folder', rel_path_key = 'changed folder'"
                       " WHERE id = 1;"),
          "rename category");
    set_text(&q, "Changed Folder");
    run_search(db, &q, &out, &info, "new category path");
    check(out.count == 4 && has_id(&out, 1) && has_id(&out, 3) &&
          has_id(&out, 7) && has_id(&out, 8),
          "category rename reindexes every book in that category");
    mkt_book_list_free(&out);

    check(exec_sql(db, "UPDATE collections SET name = 'Changed Collection',"
                       " name_key = 'changed collection' WHERE id = 20;"),
          "rename collection");
    set_text(&q, "Notable Collection");
    run_search(db, &q, &out, &info, "old collection name");
    check(out.count == 0, "collection rename removes the old collection term");
    mkt_book_list_free(&out);
    set_text(&q, "Changed Collection");
    run_search(db, &q, &out, &info, "new collection name");
    check_ids(&out, id8, 1, "collection rename indexes the new collection term");
    mkt_book_list_free(&out);

    /* Deleting the book removes it from the index. */
    check(mkt_repo_books_delete(db, 8) == MKT_OK, "delete book 8");
    set_text(&q, "Renamed");
    run_search(db, &q, &out, &info, "deleted book search");
    check(out.count == 0, "deleting a book removes it from the index");
    mkt_book_list_free(&out);

    /* Hiding a book removes it from results even though the index has it. */
    check(mkt_repo_books_hide(db, 7) == MKT_OK, "hide book 7");
    set_text(&q, "Software Design");
    run_search(db, &q, &out, &info, "hidden book search");
    check(!has_id(&out, 7), "hidden books never appear in search results");
    mkt_book_list_free(&out);
    check(exec_sql(db, "UPDATE books SET hidden = 0 WHERE id = 7;"), "unhide book 7");
}

/* ------------------------------------------------------------------------ */
/* LIKE fallback when FTS5 is missing                                       */
/* ------------------------------------------------------------------------ */

static void test_like_fallback(void) {
    const char *db_path = "test_search_tmp/fallback.db";
    remove_db_files(db_path);
    mkt_db db;
    check(mkt_db_open(&db, db_path) == MKT_OK, "open fallback database");
    check(mkt_migrate(&db, "test_search_tmp/backups_fallback") == MKT_OK,
          "migrate fallback database");
    check(exec_sql(&db,
        "INSERT INTO categories(id, name, rel_path, rel_path_key) VALUES"
        " (1, 'Fiction', 'Fiction', 'fiction');"
        "INSERT INTO books(id, category_id, filename, rel_path, rel_path_key, format,"
        " title, title_key, pub_year, country, description) VALUES"
        " (1, 1, 'fallback-book.epub', 'Fiction/fallback-book.epub',"
        "  'fiction/fallback-book.epub', 'epub', 'Fallback Book', 'fallback book',"
        "  2001, 'Egypt', 'A description with 100% literal_match text.');"
        "INSERT INTO authors(id, name, name_key) VALUES (1, 'Fallback Author', 'fallback author');"
        "INSERT INTO book_authors(book_id, author_id, position) VALUES (1, 1, 0);"),
        "seed fallback database");

    /* Drop the index: queries must fall back to LIKE and still work. */
    check(exec_sql(&db, "DROP TABLE books_fts;"), "drop the FTS5 table");

    mkt_book_query q;
    mkt_book_list out;
    mkt_search_info info;
    const long long id1[] = { 1 };

    mkt_book_query_clear(&q);
    set_text(&q, "fallback");
    run_search(&db, &q, &out, &info, "fallback search");
    check(info.method == MKT_SEARCH_METHOD_LIKE_FALLBACK && info.fallback_like &&
          !info.used_fts,
          "a missing FTS5 table reports the LIKE fallback");
    check_ids(&out, id1, 1, "LIKE fallback finds the book by title and filename");
    mkt_book_list_free(&out);

    set_text(&q, "literal_match");
    run_search(&db, &q, &out, &info, "fallback underscore escape");
    check_ids(&out, id1, 1, "LIKE fallback escapes the underscore wildcard");
    mkt_book_list_free(&out);

    set_text(&q, "100%");
    run_search(&db, &q, &out, &info, "fallback percent escape");
    check_ids(&out, id1, 1, "LIKE fallback escapes the percent wildcard");
    mkt_book_list_free(&out);

    set_text(&q, "fallback");
    q.year = 2001;
    q.format = 3;
    snprintf(q.country, sizeof q.country, "egypt");
    run_search(&db, &q, &out, &info, "fallback with filters");
    check_ids(&out, id1, 1, "LIKE fallback combines with filters");
    mkt_book_list_free(&out);

    q.year = 1999;
    run_search(&db, &q, &out, &info, "fallback filter excludes");
    check(out.count == 0, "LIKE fallback applies filters correctly");
    mkt_book_list_free(&out);

    mkt_db_close(&db);
    remove_db_files(db_path);
}

/* ------------------------------------------------------------------------ */
/* 8,000-row benchmark                                                      */
/* ------------------------------------------------------------------------ */

static double now_ms(void) {
    return (double)clock() * 1000.0 / (double)CLOCKS_PER_SEC;
}

static void bench_reset(sqlite3_stmt *stmt) {
    sqlite3_reset(stmt);
    sqlite3_clear_bindings(stmt);
}

static int bench_insert_8000(mkt_db *db) {
    static const char *const formats[4] = { "pdf", "doc", "docx", "epub" };
    static const char *const words[8] = { "Alpha", "Beta", "Gamma", "Delta",
                                           "Epsilon", "Zeta", "Eta", "Theta" };
    static const char *const countries[5] = { "Egypt", "Algeria", "Canada",
                                               "United States", "France" };
    static const char *const statuses[3] = { "currently_reading", "completed",
                                              "want_to_read" };

    sqlite3_stmt *cat = NULL, *auth = NULL, *pub = NULL, *tag = NULL, *col = NULL;
    sqlite3_stmt *book = NULL, *ba = NULL, *bt = NULL, *cb = NULL, *rp = NULL;
    if (!exec_sql(db, "BEGIN;")) return 0;
    for (int i = 0; i < 16; i++) {
        char sql[256];
        snprintf(sql, sizeof sql,
                 "INSERT INTO categories(id, name, rel_path, rel_path_key) "
                 "VALUES (%d, 'Category %02d', 'Category %02d', 'category %02d');",
                 i + 1, i, i, i);
        if (!exec_sql(db, sql)) goto fail;
    }

    if (mkt_db_prepare(db, "INSERT INTO authors(id, name, name_key) VALUES (?1, ?2, ?3);",
                       &auth) != MKT_OK ||
        mkt_db_prepare(db, "INSERT INTO publishers(id, name, name_key) VALUES (?1, ?2, ?3);",
                       &pub) != MKT_OK ||
        mkt_db_prepare(db, "INSERT INTO tags(id, name, name_key) VALUES (?1, ?2, ?3);",
                       &tag) != MKT_OK ||
        mkt_db_prepare(db, "INSERT INTO collections(id, name, name_key) VALUES (?1, ?2, ?3);",
                       &col) != MKT_OK ||
        mkt_db_prepare(db,
            "INSERT INTO books(category_id, filename, rel_path, rel_path_key, format,"
            " title, title_key, publisher_id, pub_year, country, identifiers, description)"
            " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12);", &book) != MKT_OK ||
        mkt_db_prepare(db, "INSERT INTO book_authors(book_id, author_id, position)"
                           " VALUES (?1, ?2, 0);", &ba) != MKT_OK ||
        mkt_db_prepare(db, "INSERT INTO book_tags(book_id, tag_id) VALUES (?1, ?2);",
                       &bt) != MKT_OK ||
        mkt_db_prepare(db, "INSERT INTO collection_books(collection_id, book_id)"
                           " VALUES (?1, ?2);", &cb) != MKT_OK ||
        mkt_db_prepare(db, "INSERT INTO reading_progress(book_id, status, percent)"
                           " VALUES (?1, ?2, ?3);", &rp) != MKT_OK) {
        goto fail;
    }

    for (int i = 0; i < 200; i++) {
        char name[64], key[64];
        snprintf(name, sizeof name, "Author A%05d", i);
        snprintf(key, sizeof key, "author a%05d", i);
        bench_reset(auth);
        sqlite3_bind_int(auth, 1, i + 1);
        sqlite3_bind_text(auth, 2, name, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(auth, 3, key, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(auth) != SQLITE_DONE) goto fail;
    }
    for (int i = 0; i < 50; i++) {
        char name[64], key[64];
        snprintf(name, sizeof name, "Publisher P%05d", i);
        snprintf(key, sizeof key, "publisher p%05d", i);
        bench_reset(pub);
        sqlite3_bind_int(pub, 1, i + 1);
        sqlite3_bind_text(pub, 2, name, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(pub, 3, key, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(pub) != SQLITE_DONE) goto fail;
    }
    for (int i = 0; i < 40; i++) {
        char name[64], key[64];
        snprintf(name, sizeof name, "tag %02d", i);
        snprintf(key, sizeof key, "tag %02d", i);
        bench_reset(tag);
        sqlite3_bind_int(tag, 1, i + 1);
        sqlite3_bind_text(tag, 2, name, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(tag, 3, key, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(tag) != SQLITE_DONE) goto fail;
    }
    for (int i = 0; i < 10; i++) {
        char name[64], key[64];
        snprintf(name, sizeof name, "Collection %d", i);
        snprintf(key, sizeof key, "collection %d", i);
        bench_reset(col);
        sqlite3_bind_int(col, 1, i + 1);
        sqlite3_bind_text(col, 2, name, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(col, 3, key, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(col) != SQLITE_DONE) goto fail;
    }

    for (int i = 0; i < 8000; i++) {
        char filename[64], rel[96], title[128], title_key[128], desc[160], ident[64];
        snprintf(filename, sizeof filename, "book-%04d.%s", i, formats[i % 4]);
        snprintf(rel, sizeof rel, "Category %02d/%s", i % 16, filename);
        snprintf(title, sizeof title, "Title %04d %s", i, words[i % 8]);
        snprintf(title_key, sizeof title_key, "title %04d %s", i, words[i % 8]);
        snprintf(desc, sizeof desc,
                 "Synthetic description with keyword%04d and some words.", i);
        snprintf(ident, sizeof ident, "ISBN-%08d", i);

        bench_reset(book);
        sqlite3_bind_int64(book, 1, i % 16 + 1);
        sqlite3_bind_text(book, 2, filename, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(book, 3, rel, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(book, 4, rel, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(book, 5, formats[i % 4], -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(book, 6, title, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(book, 7, title_key, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(book, 8, i % 50 + 1);
        sqlite3_bind_int(book, 9, 1950 + i % 70);
        sqlite3_bind_text(book, 10, countries[i % 5], -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(book, 11, ident, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(book, 12, desc, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(book) != SQLITE_DONE) goto fail;

        sqlite3_int64 id = sqlite3_last_insert_rowid(db->handle);

        bench_reset(ba);
        sqlite3_bind_int64(ba, 1, id);
        sqlite3_bind_int64(ba, 2, i % 200 + 1);
        if (sqlite3_step(ba) != SQLITE_DONE) goto fail;

        if (i % 3 == 0) {
            bench_reset(bt);
            sqlite3_bind_int64(bt, 1, id);
            sqlite3_bind_int64(bt, 2, i % 40 + 1);
            if (sqlite3_step(bt) != SQLITE_DONE) goto fail;
        }
        if (i % 5 == 0) {
            bench_reset(cb);
            sqlite3_bind_int64(cb, 1, i % 10 + 1);
            sqlite3_bind_int64(cb, 2, id);
            if (sqlite3_step(cb) != SQLITE_DONE) goto fail;
        }
        if (i % 2 == 0) {
            bench_reset(rp);
            sqlite3_bind_int64(rp, 1, id);
            sqlite3_bind_text(rp, 2, statuses[(i / 2) % 3], -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(rp, 3, i % 101);
            if (sqlite3_step(rp) != SQLITE_DONE) goto fail;
        }
    }

    sqlite3_finalize(cat); sqlite3_finalize(auth); sqlite3_finalize(pub);
    sqlite3_finalize(tag); sqlite3_finalize(col); sqlite3_finalize(book);
    sqlite3_finalize(ba); sqlite3_finalize(bt); sqlite3_finalize(cb); sqlite3_finalize(rp);
    (void)cat;
    if (!exec_sql(db, "COMMIT;")) {
        exec_sql(db, "ROLLBACK;");
        return 0;
    }
    return 1;

fail:
    sqlite3_finalize(cat); sqlite3_finalize(auth); sqlite3_finalize(pub);
    sqlite3_finalize(tag); sqlite3_finalize(col); sqlite3_finalize(book);
    sqlite3_finalize(ba); sqlite3_finalize(bt); sqlite3_finalize(cb); sqlite3_finalize(rp);
    exec_sql(db, "ROLLBACK;");
    return 0;
}

static void bench_query(mkt_db *db, mkt_book_query *q, size_t expect_min,
                        size_t expect_max, const char *label) {
    mkt_book_list out;
    mkt_search_info info;
    double t0 = now_ms();
    mkt_error err = mkt_repo_search_books(db, q, &out, &info);
    double ms = now_ms() - t0;
    int ok = err == MKT_OK && out.count >= expect_min && out.count <= expect_max;
    printf("benchmark: %-34s %6.2f ms  results=%d method=%d\n", label, ms,
           err == MKT_OK ? (int)out.count : -1, (int)info.method);
    check(ok, label);
    mkt_book_list_free(&out);
}

static void test_benchmark(void) {
    const char *db_path = "test_search_tmp/bench.db";
    remove_db_files(db_path);
    mkt_db db;
    check(mkt_db_open(&db, db_path) == MKT_OK, "open benchmark database");
    check(mkt_migrate(&db, "test_search_tmp/backups_bench") == MKT_OK,
          "migrate benchmark database");

    double t0 = now_ms();
    int inserted = bench_insert_8000(&db);
    double insert_ms = now_ms() - t0;
    check(inserted, "insert 8,000 synthetic books");
    if (!inserted) {
        mkt_db_close(&db);
        remove_db_files(db_path);
        return;
    }

    int total = 0;
    check(query_int(&db, "SELECT COUNT(*) FROM books;", &total) && total == 8000,
          "benchmark library holds 8,000 books");
    int fts_total = 0;
    check(query_int(&db, "SELECT COUNT(*) FROM books_fts;", &fts_total) && fts_total == 8000,
          "benchmark FTS index holds 8,000 rows");
    printf("benchmark: inserted and indexed 8000 books in %.2f ms\n", insert_ms);

    mkt_book_query q;

    /* Warm up the statement cache once, then measure. */
    mkt_book_list warm;
    mkt_search_info warm_info;
    mkt_book_query_clear(&q);
    set_text(&q, "warmup");
    (void)mkt_repo_search_books(&db, &q, &warm, &warm_info);
    mkt_book_list_free(&warm);

    mkt_book_query_clear(&q);
    set_text(&q, "alpha");
    bench_query(&db, &q, 1000, 1000, "fts title word");

    mkt_book_query_clear(&q);
    set_text(&q, "Title 1234");
    bench_query(&db, &q, 1, 1, "fts two-token exact number");

    mkt_book_query_clear(&q);
    set_text(&q, "Author A00042");
    bench_query(&db, &q, 40, 40, "fts author name");

    mkt_book_query_clear(&q);
    set_text(&q, "Publisher P00007");
    bench_query(&db, &q, 160, 160, "fts publisher name");

    mkt_book_query_clear(&q);
    set_text(&q, "keyword0042");
    bench_query(&db, &q, 1, 1, "fts description term");

    mkt_book_query_clear(&q);
    set_text(&q, "delta");
    q.format = 3;
    bench_query(&db, &q, 1000, 1000, "fts text plus format filter");

    mkt_book_query_clear(&q);
    q.author_id = 7;
    bench_query(&db, &q, 40, 40, "filter only author");

    mkt_book_query_clear(&q);
    q.format = 3;
    q.year = 1981;
    bench_query(&db, &q, 1, 200, "filter only format and year");

    mkt_book_query_clear(&q);
    set_text(&q, "al");
    bench_query(&db, &q, 1, 8000, "short LIKE query");

    /* Fallback timing with the same data: drop the FTS5 table. */
    check(exec_sql(&db, "DROP TABLE books_fts;"), "drop benchmark FTS table");
    mkt_book_query_clear(&q);
    set_text(&q, "alpha");
    bench_query(&db, &q, 1000, 1000, "like fallback text");

    mkt_book_query_clear(&q);
    set_text(&q, "delta");
    q.format = 3;
    bench_query(&db, &q, 1000, 1000, "like fallback text plus filter");

    mkt_db_close(&db);
    remove_db_files(db_path);
}

int main(void) {
    test_query_helpers();

    const char *dir = "test_search_tmp";
    const char *db_path = "test_search_tmp/search.db";
    if (!mkt_dir_create(dir)) {
        printf("FAIL: cannot create temp folder %s\n", dir);
        return 1;
    }
    remove_db_files(db_path);

    mkt_db db;
    check(mkt_db_open(&db, db_path) == MKT_OK, "open search test database");
    if (db.handle) {
        check(mkt_migrate(&db, "test_search_tmp/backups_main") == MKT_OK,
              "migrate search test database");
        check(seed_library(&db), "seed search fixture library");
        test_text_search(&db);
        test_filters(&db);
        test_options(&db);
        test_index_sync(&db);
        mkt_db_close(&db);
    }
    remove_db_files(db_path);

    test_like_fallback();
    test_benchmark();

    if (g_failures == 0) printf("test_search: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
