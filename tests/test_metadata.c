#include "library/cover_store.h"
#include "library/library_root.h"
#include "library/scanner.h"
#include "metadata/cover.h"
#include "metadata/cover_gen.h"
#include "metadata/image_util.h"
#include "metadata/metadata.h"
#include "metadata/meta_util.h"
#include "platform/data_dir.h"
#include "storage/db.h"
#include "storage/migrate.h"
#include "storage/repo_books.h"

#include <miniz.h>
#include <pdfio-content.h>
#include <pdfio.h>
#include <sqlite3.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static int g_failures = 0;

static void check(int cond, const char *what) {
    if (!cond) {
        printf("FAIL: %s\n", what);
        g_failures++;
    }
}

static bool has_text(const char *haystack, const char *needle) {
    return haystack && needle && strstr(haystack, needle) != NULL;
}

static bool write_bytes(const char *path, const void *data, size_t size) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = size == 0 || fwrite(data, 1, size, f) == size;
    fclose(f);
    return ok;
}

static bool write_text(const char *path, const char *text) {
    return write_bytes(path, text, strlen(text));
}

/* ----- ZIP fixtures (EPUB, DOCX) ----- */

typedef struct zip_entry {
    const char *name;
    const char *content;
} zip_entry;

static bool make_zip(const char *path, const zip_entry *entries, size_t count) {
    mz_zip_archive zip;
    memset(&zip, 0, sizeof zip);
    if (!mz_zip_writer_init_file(&zip, path, 0)) return false;
    bool ok = true;
    for (size_t i = 0; i < count && ok; i++) {
        if (!mz_zip_writer_add_mem(&zip, entries[i].name, entries[i].content,
                                   strlen(entries[i].content), (mz_uint)MZ_DEFAULT_LEVEL)) {
            ok = false;
        }
    }
    if (!mz_zip_writer_finalize_archive(&zip)) ok = false;
    if (!mz_zip_writer_end(&zip)) ok = false;
    return ok;
}

typedef struct zip_bin_entry {
    const char *name;
    const void *data;
    size_t size;
} zip_bin_entry;

static bool make_zip_bin(const char *path, const zip_bin_entry *entries, size_t count) {
    mz_zip_archive zip;
    memset(&zip, 0, sizeof zip);
    if (!mz_zip_writer_init_file(&zip, path, 0)) return false;
    bool ok = true;
    for (size_t i = 0; i < count && ok; i++) {
        if (!mz_zip_writer_add_mem(&zip, entries[i].name, entries[i].data,
                                   entries[i].size, (mz_uint)MZ_DEFAULT_LEVEL)) {
            ok = false;
        }
    }
    if (!mz_zip_writer_finalize_archive(&zip)) ok = false;
    if (!mz_zip_writer_end(&zip)) ok = false;
    return ok;
}

static bool write_epub_fixture(const char *path, const char *metadata_xml);
static bool write_epub_fixture_into(const char *root, const char *name);

static bool write_epub_fixture(const char *path, const char *metadata_xml) {
    char opf[4096];
    snprintf(opf, sizeof opf,
             "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
             "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"3.0\">\n"
             " <metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">\n"
             "%s\n"
             " </metadata>\n"
             " <manifest/><spine/>\n"
             "</package>\n", metadata_xml);
    zip_entry entries[] = {
        { "mimetype", "application/epub+zip" },
        { "META-INF/container.xml",
          "<?xml version=\"1.0\"?>\n"
          "<container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">\n"
          "  <rootfiles>\n"
          "    <rootfile full-path=\"OEBPS/content.opf\" "
          "media-type=\"application/oebps-package+xml\"/>\n"
          "  </rootfiles>\n"
          "</container>\n" },
        { "OEBPS/content.opf", opf }
    };
    return make_zip(path, entries, sizeof entries / sizeof entries[0]);
}

static bool write_docx_fixture(const char *path, const char *core_xml, const char *app_xml) {
    zip_entry entries[3] = {
        { "[Content_Types].xml", "<?xml version=\"1.0\"?><Types/>" },
        { "docProps/core.xml", core_xml },
        { "docProps/app.xml", app_xml }
    };
    size_t count = app_xml ? 3 : 2;
    return make_zip(path, entries, count);
}

/* ----- PDF fixtures ----- */

static bool write_pdf_fixture(const char *path, bool encrypted) {
    pdfio_rect_t box = { 0.0, 0.0, 612.0, 792.0 };
    pdfio_file_t *pdf = pdfioFileCreate(path, "1.7", &box, NULL, NULL, NULL);
    if (!pdf) return false;
    if (encrypted) {
        if (!pdfioFileSetPermissions(pdf, PDFIO_PERMISSION_ALL, PDFIO_ENCRYPTION_RC4_128,
                                     "owner-pw", "user-pw")) {
            pdfioFileClose(pdf);
            return false;
        }
    }
    pdfioFileSetTitle(pdf, "PDF Title");
    pdfioFileSetAuthor(pdf, "Ann Author; Bob Writer");
    pdfioFileSetSubject(pdf, "PDF subject text");
    pdfioFileSetKeywords(pdf, "one, two");
    pdfioFileSetLanguage(pdf, "de-DE");
    pdfioFileSetCreationDate(pdf, (time_t)1600000000); /* 2020-09-13 */
    pdfioFileSetModificationDate(pdf, (time_t)1600000100);
    pdfio_dict_t *dict = pdfioDictCreate(pdf);
    if (!dict) {
        pdfioFileClose(pdf);
        return false;
    }
    pdfio_stream_t *st = pdfioFileCreatePage(pdf, dict);
    if (!st) {
        pdfioFileClose(pdf);
        return false;
    }
    pdfioStreamClose(st);
    return pdfioFileClose(pdf);
}

static bool write_pdf_empty_fixture(const char *path) {
    pdfio_rect_t box = { 0.0, 0.0, 612.0, 792.0 };
    pdfio_file_t *pdf = pdfioFileCreate(path, "1.7", &box, NULL, NULL, NULL);
    if (!pdf) return false;
    pdfio_dict_t *dict = pdfioDictCreate(pdf);
    if (!dict) {
        pdfioFileClose(pdf);
        return false;
    }
    pdfio_stream_t *st = pdfioFileCreatePage(pdf, dict);
    if (!st) {
        pdfioFileClose(pdf);
        return false;
    }
    pdfioStreamClose(st);
    return pdfioFileClose(pdf);
}

/* ----- OLE2 / DOC fixture ----- */

static void wr16(unsigned char *p, uint16_t v) {
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
}

static void wr32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
    p[2] = (unsigned char)((v >> 16) & 0xFF);
    p[3] = (unsigned char)((v >> 24) & 0xFF);
}

static void wr64(unsigned char *p, uint64_t v) {
    wr32(p, (uint32_t)v);
    wr32(p + 4, (uint32_t)(v >> 32));
}

static void put_wide_name(unsigned char *entry, const char *ascii) {
    size_t len = strlen(ascii);
    for (size_t i = 0; i <= len; i++) {
        wr16(entry + i * 2, (uint16_t)(unsigned char)ascii[i]);
    }
    wr16(entry + 0x40, (uint16_t)((len + 1) * 2));
}

typedef struct doc_prop {
    uint32_t id;
    const char *text; /* used when not a filetime */
    bool filetime;
    uint64_t ft;
} doc_prop;

static size_t lpstr_size(const char *s) {
    size_t len = strlen(s) + 1;
    return 8 + ((len + 3) & ~(size_t)3);
}

static bool write_doc_fixture(const char *path) {
    const doc_prop props[] = {
        { 2, "DOC Title", false, 0 },
        { 3, "DOC Subject", false, 0 },
        { 4, "Doc Author; Second Author", false, 0 },
        { 5, "doc, keywords", false, 0 },
        { 6, "Doc comments text", false, 0 },
        { 8, "Doc Editor", false, 0 },
        { 18, "Doc Writer App", false, 0 },
        { 12, NULL, true, 132681888000000000ULL } /* 2021-06-15 */
    };
    const size_t prop_count = sizeof props / sizeof props[0];

    unsigned char stream[4096];
    memset(stream, 0, sizeof stream);
    wr16(stream, 0xFFFE);
    wr16(stream + 4, 2);
    wr32(stream + 24, 1);
    /* SummaryInformation FMTID */
    static const unsigned char fmtid[16] = { 0xE0, 0x9F, 0xF2, 0x30, 0xF9, 0x4F, 0x68, 0x10,
                                             0xAB, 0x91, 0x08, 0x00, 0x2B, 0x27, 0xB3, 0xD9 };
    memcpy(stream + 28, fmtid, 16);
    wr32(stream + 44, 48);

    unsigned char *sec = stream + 48;
    size_t count = 1 + prop_count;
    size_t off = 8 + count * 8;
    off = (off + 3) & ~(size_t)3;
    size_t values = off;

    /* Property 1: codepage 1252 */
    wr32(sec + 8, 1);
    wr32(sec + 12, (uint32_t)values);
    wr32(sec + values, 2);
    wr16(sec + values + 4, 1252);
    values += 8;

    for (size_t i = 0; i < prop_count; i++) {
        size_t pair = 8 + (i + 1) * 8;
        wr32(sec + pair, props[i].id);
        wr32(sec + pair + 4, (uint32_t)values);
        if (props[i].filetime) {
            wr32(sec + values, 0x40);
            wr64(sec + values + 4, props[i].ft);
            values += 12;
        } else {
            size_t len = strlen(props[i].text) + 1;
            wr32(sec + values, 0x1E);
            wr32(sec + values + 4, (uint32_t)len);
            memcpy(sec + values + 8, props[i].text, len);
            values += lpstr_size(props[i].text);
        }
        values = (values + 3) & ~(size_t)3;
    }
    wr32(sec, (uint32_t)values);
    wr32(sec + 4, (uint32_t)count);
    (void)off;

    /* OLE2 file: 512-byte header + 10 sectors of 512 bytes. */
    unsigned char file[512 + 10 * 512];
    memset(file, 0, sizeof file);
    static const unsigned char ole_sig[8] = { 0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1 };
    memcpy(file, ole_sig, 8);
    wr16(file + 0x18, 0x003E);
    wr16(file + 0x1A, 0x0003);
    wr16(file + 0x1C, 0xFFFE);
    wr16(file + 0x1E, 9);
    wr16(file + 0x20, 6);
    wr32(file + 0x2C, 1); /* one FAT sector */
    wr32(file + 0x30, 1); /* first directory sector */
    wr32(file + 0x38, 4096);
    wr32(file + 0x3C, 0xFFFFFFFE);
    wr32(file + 0x40, 0);
    wr32(file + 0x44, 0xFFFFFFFE);
    wr32(file + 0x48, 0);
    for (int i = 0; i < 109; i++) wr32(file + 0x4C + i * 4, 0xFFFFFFFF);
    wr32(file + 0x4C, 0); /* FAT is sector 0 */

    unsigned char *fat = file + 512;
    for (size_t i = 0; i < 128; i++) wr32(fat + i * 4, 0xFFFFFFFF);
    wr32(fat + 0, 0xFFFFFFFD); /* FATSECT */
    wr32(fat + 4, 0xFFFFFFFE); /* directory ends */
    for (uint32_t s = 2; s < 9; s++) wr32(fat + s * 4, s + 1);
    wr32(fat + 9 * 4, 0xFFFFFFFE);

    unsigned char *dir = file + 512 * 2;
    /* Root entry */
    put_wide_name(dir, "Root Entry");
    dir[0x42] = 5;
    dir[0x43] = 1;
    wr32(dir + 0x44, 0xFFFFFFFF);
    wr32(dir + 0x48, 0xFFFFFFFF);
    wr32(dir + 0x4C, 1); /* child: SummaryInformation */
    wr32(dir + 0x74, 0xFFFFFFFE);
    wr64(dir + 0x78, 0);
    /* SummaryInformation entry */
    unsigned char *sum = dir + 128;
    put_wide_name(sum, "\x05SummaryInformation");
    sum[0x42] = 2;
    sum[0x43] = 1;
    wr32(sum + 0x44, 0xFFFFFFFF);
    wr32(sum + 0x48, 0xFFFFFFFF);
    wr32(sum + 0x4C, 0xFFFFFFFF);
    wr32(sum + 0x74, 2);
    wr64(sum + 0x78, 4096);

    memcpy(file + 512 * 3, stream, sizeof stream);
    return write_bytes(path, file, sizeof file);
}

/* ----- Database helpers ----- */

static int query_int(mkt_db *db, const char *sql) {
    sqlite3_stmt *stmt = NULL;
    int value = -1;
    if (mkt_db_prepare(db, sql, &stmt) == MKT_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) value = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);
    }
    return value;
}

static bool query_text(mkt_db *db, const char *sql, const char *rel_path,
                       char *out, size_t cap) {
    if (out && cap) out[0] = '\0';
    sqlite3_stmt *stmt = NULL;
    bool ok = false;
    if (mkt_db_prepare(db, sql, &stmt) == MKT_OK) {
        sqlite3_bind_text(stmt, 1, rel_path, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            const unsigned char *t = sqlite3_column_text(stmt, 0);
            ok = t != NULL;
            if (t && out && cap) snprintf(out, cap, "%s", (const char *)t);
        }
        sqlite3_finalize(stmt);
    }
    return ok;
}

#ifdef _WIN32
static bool remove_tree_w(const wchar_t *path) {
    wchar_t pattern[1400];
    swprintf(pattern, sizeof pattern / sizeof pattern[0], L"%ls\\*", path);
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(pattern, &data);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;
            wchar_t child[1400];
            swprintf(child, sizeof child / sizeof child[0], L"%ls\\%ls", path, data.cFileName);
            if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) remove_tree_w(child);
            else DeleteFileW(child);
        } while (FindNextFileW(find, &data));
        FindClose(find);
    }
    return RemoveDirectoryW(path) != 0;
}
#endif

static void test_readers(const char *base) {
    char path[512];
    mkt_metadata m;

    /* EPUB with full metadata */
    snprintf(path, sizeof path, "%s/full.epub", base);
    check(write_epub_fixture(path,
        "<dc:title>  The   Sand Book </dc:title>\n"
        "<dc:creator>Jane Doe</dc:creator>\n"
        "<dc:creator>John Roe</dc:creator>\n"
        "<dc:publisher>Example Press</dc:publisher>\n"
        "<dc:date>2021-06-15</dc:date>\n"
        "<dc:language>en</dc:language>\n"
        "<dc:identifier>urn:isbn:9780000000001</dc:identifier>\n"
        "<dc:identifier>ISBN2</dc:identifier>\n"
        "<dc:description>A story &amp; more.</dc:description>\n"
        "<dc:subject>Adventure</dc:subject>"), "write full epub");
    check(mkt_metadata_read(path, "epub", &m) == MKT_OK, "read full epub");
    check(strcmp(m.title, "The Sand Book") == 0, "epub title trimmed");
    check(m.title_source == MKT_META_SOURCE_DOCUMENT, "epub title source document");
    check(m.author_count == 2, "epub has two authors");
    check(strcmp(m.authors[0], "Jane Doe") == 0, "epub first author");
    check(strcmp(m.authors[1], "John Roe") == 0, "epub second author");
    check(strcmp(m.publisher, "Example Press") == 0, "epub publisher");
    check(strcmp(m.pub_date, "2021-06-15") == 0, "epub date");
    check(m.pub_year == 2021, "epub year");
    check(strcmp(m.language, "en") == 0, "epub language");
    check(has_text(m.identifiers, "urn:isbn:9780000000001") && has_text(m.identifiers, "ISBN2"),
          "epub identifiers joined");
    check(strcmp(m.description, "A story & more.") == 0, "epub description with entity");
    check(has_text(m.raw, "\"title\":\"The Sand Book\""), "epub raw JSON has title");
    check(!m.encrypted && !m.error[0], "epub no error");

    /* EPUB with missing values: nothing is fabricated. */
    snprintf(path, sizeof path, "%s/min.epub", base);
    check(write_epub_fixture(path, "<dc:title>Only Title</dc:title>"), "write minimal epub");
    check(mkt_metadata_read(path, "epub", &m) == MKT_OK, "read minimal epub");
    check(strcmp(m.title, "Only Title") == 0, "minimal epub title");
    check(m.author_count == 0, "minimal epub no authors");
    check(m.publisher[0] == '\0' && m.pub_year == 0 && m.description[0] == '\0' &&
          m.language[0] == '\0' && m.identifiers[0] == '\0', "minimal epub missing values stay empty");

    /* EPUB with subject only: subject fills description, not fabricated text. */
    snprintf(path, sizeof path, "%s/subject.epub", base);
    check(write_epub_fixture(path, "<dc:title>Sub</dc:title><dc:subject>History; Science</dc:subject>"),
          "write subject epub");
    check(mkt_metadata_read(path, "epub", &m) == MKT_OK, "read subject epub");
    check(strcmp(m.description, "History; Science") == 0, "epub subject used as description");

    /* DOCX with core and app properties */
    snprintf(path, sizeof path, "%s/full.docx", base);
    check(write_docx_fixture(path,
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<cp:coreProperties xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\" "
        "xmlns:dc=\"http://purl.org/dc/elements/1.1/\" xmlns:dcterms=\"http://purl.org/dc/terms/\">\n"
        " <dc:title>Word Book &lt;1&gt;</dc:title>\n"
        " <dc:creator>Ada Writer</dc:creator>\n"
        " <cp:subject>Testing</cp:subject>\n"
        " <dc:description>Word description.</dc:description>\n"
        " <dc:language>fr</dc:language>\n"
        " <dc:identifier>doc-id-1</dc:identifier>\n"
        " <cp:keywords>alpha; beta</cp:keywords>\n"
        " <dcterms:created>2019-03-04T05:06:07Z</dcterms:created>\n"
        "</cp:coreProperties>\n",
        "<?xml version=\"1.0\"?>\n"
        "<Properties xmlns=\"http://schemas.openxmlformats.org/officeDocument/2006/extended-properties\">\n"
        " <Application>Microsoft Word</Application>\n"
        " <Company>ACME</Company>\n"
        " <Pages>12</Pages>\n"
        "</Properties>\n"), "write full docx");
    check(mkt_metadata_read(path, "docx", &m) == MKT_OK, "read full docx");
    check(strcmp(m.title, "Word Book <1>") == 0, "docx title with entity");
    check(m.author_count == 1 && strcmp(m.authors[0], "Ada Writer") == 0, "docx author");
    check(m.publisher[0] == '\0', "docx has no publisher");
    check(m.pub_year == 2019, "docx year from created date");
    check(strcmp(m.language, "fr") == 0, "docx language");
    check(strcmp(m.identifiers, "doc-id-1") == 0, "docx identifier");
    check(strcmp(m.description, "Word description.") == 0, "docx description");
    check(has_text(m.raw, "\"application\":\"Microsoft Word\""), "docx raw application");
    check(has_text(m.raw, "\"company\":\"ACME\""), "docx raw company");

    /* DOCX without description: subject fallback. */
    snprintf(path, sizeof path, "%s/min.docx", base);
    check(write_docx_fixture(path,
        "<cp:coreProperties xmlns:cp=\"x\" xmlns:dc=\"y\">"
        "<dc:title>Min Word</dc:title><cp:subject>Only Subject</cp:subject>"
        "</cp:coreProperties>", NULL), "write minimal docx");
    check(mkt_metadata_read(path, "docx", &m) == MKT_OK, "read minimal docx");
    check(strcmp(m.title, "Min Word") == 0 && m.author_count == 0 && m.pub_year == 0,
          "minimal docx fields");
    check(strcmp(m.description, "Only Subject") == 0, "docx subject fills description");
    check(m.publisher[0] == '\0' && m.language[0] == '\0', "minimal docx missing values");

    /* DOC (OLE2 SummaryInformation) */
    snprintf(path, sizeof path, "%s/full.doc", base);
    check(write_doc_fixture(path), "write doc fixture");
    check(mkt_metadata_read(path, "doc", &m) == MKT_OK, "read full doc");
    check(strcmp(m.title, "DOC Title") == 0, "doc title");
    check(m.author_count == 2 && strcmp(m.authors[0], "Doc Author") == 0 &&
          strcmp(m.authors[1], "Second Author") == 0, "doc authors split");
    check(strcmp(m.description, "Doc comments text") == 0, "doc comments as description");
    check(m.pub_year == 0, "doc does not invent a year");
    check(has_text(m.raw, "\"keywords\":\"doc, keywords\""), "doc raw keywords");
    check(has_text(m.raw, "\"application\":\"Doc Writer App\""), "doc raw application");
    check(has_text(m.raw, "\"create_time\":\"2021-06-15T00:00:00Z\""), "doc create time");
    check(m.publisher[0] == '\0' && m.language[0] == '\0' && m.identifiers[0] == '\0',
          "doc missing values stay empty");

    /* PDF with Info metadata */
    snprintf(path, sizeof path, "%s/full.pdf", base);
    check(write_pdf_fixture(path, false), "write pdf fixture");
    check(mkt_metadata_read(path, "pdf", &m) == MKT_OK, "read full pdf");
    check(strcmp(m.title, "PDF Title") == 0, "pdf title");
    check(m.author_count == 2 && strcmp(m.authors[0], "Ann Author") == 0 &&
          strcmp(m.authors[1], "Bob Writer") == 0, "pdf authors");
    check(strcmp(m.description, "PDF subject text") == 0, "pdf subject as description");
    check(strcmp(m.language, "de-DE") == 0, "pdf language");
    check(m.pub_year == 0 && m.pub_date[0] == '\0', "pdf creation date is not a pub year");
    check(has_text(m.raw, "\"creation_date\":\"2020-09-13T"), "pdf raw creation date");
    check(has_text(m.raw, "\"pages\":\"1\""), "pdf raw page count");
    check(m.publisher[0] == '\0' && m.identifiers[0] == '\0', "pdf missing values stay empty");

    /* PDF without Info metadata */
    snprintf(path, sizeof path, "%s/empty.pdf", base);
    check(write_pdf_empty_fixture(path), "write empty pdf fixture");
    check(mkt_metadata_read(path, "pdf", &m) == MKT_OK, "read empty pdf");
    check(m.title[0] == '\0' && m.author_count == 0 && m.description[0] == '\0' &&
          m.pub_year == 0 && m.title_source == MKT_META_SOURCE_NONE, "empty pdf has no invented fields");

    /* Corrupt files are rejected and clear previous output. */
    snprintf(path, sizeof path, "%s/corrupt.bin", base);
    check(write_text(path, "this is not a book file"), "write corrupt file");
    const char *formats[] = { "pdf", "doc", "docx", "epub" };
    for (size_t i = 0; i < 4; i++) {
        mkt_metadata_init(&m);
        mkt_meta_copy(m.title, sizeof m.title, "stale");
        mkt_error err = mkt_metadata_read(path, formats[i], &m);
        check(err != MKT_OK, "corrupt file returns an error");
        check(m.title[0] == '\0' && m.error[0] != '\0', "corrupt file clears output with message");
    }

    /* Encrypted PDF cannot be opened with no password. */
    snprintf(path, sizeof path, "%s/encrypted.pdf", base);
    check(write_pdf_fixture(path, true), "write encrypted pdf fixture");
    mkt_error err = mkt_metadata_read(path, "pdf", &m);
    check(err != MKT_OK, "encrypted pdf is rejected without password");
    check(m.encrypted, "encrypted pdf marked encrypted");

    /* Encrypted DOCX is an OLE2 compound file, not a ZIP. */
    snprintf(path, sizeof path, "%s/encrypted.docx", base);
    unsigned char ole_head[64];
    memset(ole_head, 0, sizeof ole_head);
    static const unsigned char ole_sig[8] = { 0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1 };
    memcpy(ole_head, ole_sig, 8);
    check(write_bytes(path, ole_head, sizeof ole_head), "write encrypted docx fixture");
    err = mkt_metadata_read(path, "docx", &m);
    check(err != MKT_OK && m.encrypted, "encrypted docx marked encrypted");

    /* EPUB with encryption.xml and no container is rejected as encrypted. */
    snprintf(path, sizeof path, "%s/encrypted.epub", base);
    zip_entry enc_entries[] = { { "META-INF/encryption.xml", "<encryption/>" } };
    check(make_zip(path, enc_entries, 1), "write encrypted epub fixture");
    err = mkt_metadata_read(path, "epub", &m);
    check(err != MKT_OK && m.encrypted, "encrypted epub marked encrypted");

    /* Malformed XML inside a valid ZIP is an error, not a crash. */
    snprintf(path, sizeof path, "%s/bad.docx", base);
    check(write_docx_fixture(path, "<cp:coreProperties><dc:title>Broken", NULL), "write bad docx");
    err = mkt_metadata_read(path, "docx", &m);
    check(err != MKT_OK && m.error[0] != '\0', "malformed docx rejected");
    snprintf(path, sizeof path, "%s/bad.epub", base);
    zip_entry bad_entries[] = {
        { "META-INF/container.xml",
          "<container><rootfiles><rootfile full-path=\"a.opf\"/></rootfiles></container>" },
        { "a.opf", "<package><metadata><dc:title>Broken" }
    };
    check(make_zip(path, bad_entries, 2), "write bad epub");
    err = mkt_metadata_read(path, "epub", &m);
    check(err != MKT_OK && m.error[0] != '\0', "malformed epub rejected");

    check(mkt_metadata_read(path, "txt", &m) == MKT_ERR_UNSUPPORTED, "unknown format unsupported");
}

static void test_scanner(const char *base) {
    char root[512], db_path[512], path[512];
    snprintf(root, sizeof root, "%s/lib", base);
    snprintf(db_path, sizeof db_path, "%s/lib.db", base);
    check(mkt_dir_create(root), "create library root");

    check(write_epub_fixture_into(root, "book.epub"), "write library epub");
    snprintf(path, sizeof path, "%s/book.pdf", root);
    check(write_pdf_fixture(path, false), "write library pdf");
    snprintf(path, sizeof path, "%s/word.docx", root);
    check(write_docx_fixture(path,
        "<cp:coreProperties xmlns:cp=\"x\" xmlns:dc=\"y\">"
        "<dc:title>First Title</dc:title><dc:creator>Writer One</dc:creator>"
        "<dcterms:created xmlns:dcterms=\"z\">2018-01-01</dcterms:created>"
        "</cp:coreProperties>", NULL), "write library docx");
    snprintf(path, sizeof path, "%s/legacy.doc", root);
    check(write_doc_fixture(path), "write library doc");
    snprintf(path, sizeof path, "%s/broken.epub", root);
    check(write_text(path, "not a zip"), "write broken epub");

    mkt_db db;
    check(mkt_db_open(&db, db_path) == MKT_OK, "open metadata test db");
    check(mkt_migrate(&db, "test_metadata_tmp/backups") == MKT_OK, "migrate metadata test db");
    check(mkt_library_set_root(&db, root) == MKT_OK, "set metadata library root");

    mkt_scan_report rep;
    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK, "scan library for metadata");
    check(rep.files_found == 5 && rep.books_added == 5, "scan adds five books");
    check(rep.errors == 0, "metadata failures are not scan errors");
    check(rep.metadata_read == 5, "metadata read for five new files");

    char text[4096];
    long long book_id = query_int(&db, "SELECT id FROM books WHERE rel_path='book.epub';");
    check(query_text(&db, "SELECT title FROM books WHERE rel_path=?1;", "book.epub", text, sizeof text) &&
          strcmp(text, "And Then There Were None") == 0, "stored epub title");
    check(query_int(&db, "SELECT COUNT(*) FROM books WHERE rel_path='book.epub' AND title_source='document';") == 1,
          "stored epub title source");
    check(query_int(&db, "SELECT COUNT(*) FROM book_authors ba JOIN books b ON b.id=ba.book_id "
                         "WHERE b.rel_path='book.epub';") == 2, "stored epub authors");
    check(query_int(&db, "SELECT COUNT(*) FROM books b JOIN publishers p ON p.id=b.publisher_id "
                         "WHERE b.rel_path='book.epub' AND p.name='Test House';") == 1,
          "stored epub publisher");
    check(query_int(&db, "SELECT pub_year FROM books WHERE rel_path='book.epub';") == 2015,
          "stored epub year");
    check(query_text(&db, "SELECT language FROM books WHERE rel_path=?1;", "book.epub", text, sizeof text) &&
          strcmp(text, "en") == 0, "stored epub language");
    check(query_text(&db, "SELECT description FROM books WHERE rel_path=?1;", "book.epub", text, sizeof text) &&
          strcmp(text, "Library description.") == 0, "stored epub description");
    check(query_text(&db, "SELECT identifiers FROM books WHERE rel_path=?1;", "book.epub", text, sizeof text) &&
          has_text(text, "ID-1"), "stored epub identifiers");
    check(query_text(&db, "SELECT raw_metadata FROM books WHERE rel_path=?1;", "book.epub", text, sizeof text) &&
          has_text(text, "\"title\":\"And Then There Were None\""), "stored epub raw metadata");
    check(query_int(&db, "SELECT COUNT(*) FROM books WHERE rel_path='book.epub' AND metadata_checked_at IS NOT NULL;") == 1,
          "epub marked metadata checked");
    (void)book_id;

    check(query_text(&db, "SELECT title FROM books WHERE rel_path=?1;", "book.pdf", text, sizeof text) &&
          strcmp(text, "PDF Title") == 0, "stored pdf title");
    check(query_int(&db, "SELECT pub_year IS NULL FROM books WHERE rel_path='book.pdf';") == 1,
          "pdf year stays NULL");
    check(query_text(&db, "SELECT title FROM books WHERE rel_path=?1;", "word.docx", text, sizeof text) &&
          strcmp(text, "First Title") == 0, "stored docx title");
    check(query_int(&db, "SELECT COUNT(*) FROM book_authors ba JOIN books b ON b.id=ba.book_id "
                         "JOIN authors a ON a.id=ba.author_id "
                         "WHERE b.rel_path='word.docx' AND a.name='Writer One';") == 1,
          "stored docx author");
    check(query_text(&db, "SELECT title FROM books WHERE rel_path=?1;", "legacy.doc", text, sizeof text) &&
          strcmp(text, "DOC Title") == 0, "stored doc title");
    check(query_int(&db, "SELECT title IS NULL AND metadata_checked_at IS NOT NULL FROM books "
                         "WHERE rel_path='broken.epub';") == 1,
          "broken file has no title but is checked");

    /* Rescanning unchanged files must not read metadata again. */
    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK, "second scan for metadata");
    check(rep.metadata_read == 0, "unchanged files skip metadata extraction");
    check(rep.books_unchanged == 5 && rep.books_updated == 0, "second scan unchanged");
    check(query_text(&db, "SELECT title FROM books WHERE rel_path=?1;", "word.docx", text, sizeof text) &&
          strcmp(text, "First Title") == 0, "metadata kept after rescan");

    /* Changed file gets new metadata, and a user title is preserved. */
    snprintf(path, sizeof path, "%s/word.docx", root);
    check(write_docx_fixture(path,
        "<cp:coreProperties xmlns:cp=\"x\" xmlns:dc=\"y\">"
        "<dc:title>Second Title Which Is Longer</dc:title>"
        "<dc:creator>Writer Two</dc:creator>"
        "</cp:coreProperties>", NULL), "rewrite docx");
    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK, "scan after docx change");
    check(rep.books_updated == 1 && rep.metadata_read == 1, "changed file extracts metadata once");
    check(query_text(&db, "SELECT title FROM books WHERE rel_path=?1;", "word.docx", text, sizeof text) &&
          strcmp(text, "Second Title Which Is Longer") == 0, "docx title updated");
    check(query_int(&db, "SELECT COUNT(*) FROM book_authors ba JOIN books b ON b.id=ba.book_id "
                         "JOIN authors a ON a.id=ba.author_id "
                         "WHERE b.rel_path='word.docx' AND a.name='Writer Two';") == 1,
          "docx author replaced");
    check(query_int(&db, "SELECT COUNT(*) FROM book_authors ba JOIN books b ON b.id=ba.book_id "
                         "JOIN authors a ON a.id=ba.author_id "
                         "WHERE b.rel_path='word.docx' AND a.name='Writer One';") == 0,
          "old docx author association removed");

    /* A user-edited title must not be overwritten by extraction. */
    check(mkt_db_exec(&db, "UPDATE books SET title='My Title', title_key='my title', "
                           "title_source='user' WHERE rel_path='word.docx';") == MKT_OK,
          "set user title");
    check(write_docx_fixture(path,
        "<cp:coreProperties xmlns:cp=\"x\" xmlns:dc=\"y\">"
        "<dc:title>Third Title From File</dc:title><dc:creator>Writer Three</dc:creator>"
        "</cp:coreProperties>", NULL), "rewrite docx again");
    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK, "scan after second docx change");
    check(rep.books_updated == 1 && rep.metadata_read == 1, "second change extracts once");
    check(query_text(&db, "SELECT title FROM books WHERE rel_path=?1;", "word.docx", text, sizeof text) &&
          strcmp(text, "My Title") == 0, "user title preserved on rescan");
    check(query_int(&db, "SELECT COUNT(*) FROM book_authors ba JOIN books b ON b.id=ba.book_id "
                         "JOIN authors a ON a.id=ba.author_id "
                         "WHERE b.rel_path='word.docx' AND a.name='Writer Three';") == 1,
          "other metadata still updated with user title");

    mkt_db_close(&db);
}

/* Helper: write the library EPUB used by the scanner test. */
static bool write_epub_fixture_into(const char *root, const char *name) {
    char path[600];
    snprintf(path, sizeof path, "%s/%s", root, name);
    return write_epub_fixture(path,
        "<dc:title>And Then There Were None</dc:title>\n"
        "<dc:creator>Agatha Christie</dc:creator>\n"
        "<dc:creator>Second Writer</dc:creator>\n"
        "<dc:publisher>Test House</dc:publisher>\n"
        "<dc:date>2015</dc:date>\n"
        "<dc:language>en</dc:language>\n"
        "<dc:identifier>ID-1</dc:identifier>\n"
        "<dc:description>Library description.</dc:description>");
}

/* ----- Cover tests (T10) ----- */

static void fill_sample_rgb(unsigned char *rgb, int w, int h) {
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            unsigned char *p = rgb + ((size_t)y * (size_t)w + (size_t)x) * 3;
            p[0] = (unsigned char)(30 + x * 20);
            p[1] = (unsigned char)(80 + y * 15);
            p[2] = 140;
        }
    }
}

static bool file_exists_path(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fclose(f);
    return true;
}

static long long book_id_for(mkt_db *db, const char *rel_path) {
    sqlite3_stmt *stmt = NULL;
    long long id = 0;
    if (mkt_db_prepare(db, "SELECT id FROM books WHERE rel_path = ?1;", &stmt) == MKT_OK) {
        sqlite3_bind_text(stmt, 1, rel_path, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) == SQLITE_ROW) id = sqlite3_column_int64(stmt, 0);
        sqlite3_finalize(stmt);
    }
    return id;
}

static bool make_epub_cover_fixture(const char *path, const unsigned char *img, size_t img_size,
                                    bool use_meta) {
    char opf[4096];
    if (use_meta) {
        snprintf(opf, sizeof opf,
                 "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
                 "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"2.0\">\n"
                 " <metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">\n"
                 "  <dc:title>Covered Book</dc:title>\n"
                 "  <meta name=\"cover\" content=\"c1\"/>\n"
                 " </metadata>\n"
                 " <manifest>\n"
                 "  <item id=\"c1\" href=\"../cover.png\" media-type=\"image/png\"/>\n"
                 " </manifest><spine/>\n"
                 "</package>\n");
    } else {
        snprintf(opf, sizeof opf,
                 "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
                 "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"3.0\">\n"
                 " <metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">\n"
                 "  <dc:title>Covered Book</dc:title>\n"
                 " </metadata>\n"
                 " <manifest>\n"
                 "  <item id=\"c1\" href=\"images/cover.png\" media-type=\"image/png\" properties=\"cover-image\"/>\n"
                 " </manifest><spine/>\n"
                 "</package>\n");
    }
    char container[] =
        "<?xml version=\"1.0\"?>\n"
        "<container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">\n"
        "  <rootfiles><rootfile full-path=\"OEBPS/content.opf\" "
        "media-type=\"application/oebps-package+xml\"/></rootfiles>\n"
        "</container>\n";
    const char *cover_entry = use_meta ? "cover.png" : "OEBPS/images/cover.png";
    zip_bin_entry entries[4] = {
        { "mimetype", "application/epub+zip", 20 },
        { "META-INF/container.xml", container, strlen(container) },
        { "OEBPS/content.opf", opf, strlen(opf) },
        { cover_entry, img, img_size }
    };
    return make_zip_bin(path, entries, 4);
}

static bool write_docx_thumb_fixture(const char *path, const void *jpg, size_t jpg_size) {
    const char *core = "<cp:coreProperties xmlns:cp=\"x\" xmlns:dc=\"y\"><dc:title>Thumb Doc</dc:title></cp:coreProperties>";
    zip_bin_entry entries[] = {
        { "[Content_Types].xml", "<?xml version=\"1.0\"?><Types/>", 28 },
        { "docProps/core.xml", core, strlen(core) },
        { "docProps/thumbnail.jpeg", jpg, jpg_size }
    };
    return make_zip_bin(path, entries, sizeof entries / sizeof entries[0]);
}

static bool write_pdf_image_fixture(const char *path, const char *jpg_path) {
    pdfio_file_t *pdf = pdfioFileCreate(path, "1.7", NULL, NULL, NULL, NULL);
    if (!pdf) return false;
    pdfio_obj_t *image = pdfioFileCreateImageObjFromFile(pdf, jpg_path, true);
    if (!image) {
        pdfioFileClose(pdf);
        return false;
    }
    pdfio_dict_t *dict = pdfioDictCreate(pdf);
    if (!dict || !pdfioPageDictAddImage(dict, "Im1", image)) {
        pdfioFileClose(pdf);
        return false;
    }
    pdfio_stream_t *page = pdfioFileCreatePage(pdf, dict);
    if (!page) {
        pdfioFileClose(pdf);
        return false;
    }
    pdfioStreamClose(page);
    return pdfioFileClose(pdf);
}

static void test_covers_readers(const char *base) {
    char path[600], jpg_path[600], png_path[600];
    unsigned char rgb[16 * 12 * 3];
    fill_sample_rgb(rgb, 16, 12);

    unsigned char *png = NULL;
    size_t png_size = 0;
    check(mkt_image_encode_png(rgb, 16, 12, &png, &png_size), "encode sample png");
    snprintf(png_path, sizeof png_path, "%s/sample.png", base);
    check(write_bytes(png_path, png, png_size), "write sample png");

    unsigned char *jpg = NULL;
    size_t jpg_size = 0;
    check(mkt_image_encode_jpeg(rgb, 16, 12, 85, &jpg, &jpg_size), "encode sample jpeg");
    snprintf(jpg_path, sizeof jpg_path, "%s/sample.jpg", base);
    check(write_bytes(jpg_path, jpg, jpg_size), "write sample jpeg");

    mkt_cover_image img;
    memset(&img, 0, sizeof img);

    /* EPUB 3 declared cover-image property. */
    snprintf(path, sizeof path, "%s/cover3.epub", base);
    check(make_epub_cover_fixture(path, png, png_size, false), "write epub3 cover fixture");
    check(mkt_cover_extract(path, "epub", &img) == MKT_OK, "extract epub3 cover");
    check(strcmp(img.ext, "png") == 0 && img.width == 16 && img.height == 12,
          "epub3 cover is the declared png");
    mkt_cover_image_free(&img);

    /* EPUB 2 meta name=cover with a path that climbs out of the OPF folder. */
    snprintf(path, sizeof path, "%s/cover2.epub", base);
    check(make_epub_cover_fixture(path, png, png_size, true), "write epub2 cover fixture");
    check(mkt_cover_extract(path, "epub", &img) == MKT_OK, "extract epub2 cover");
    check(strcmp(img.ext, "png") == 0, "epub2 meta cover found");
    mkt_cover_image_free(&img);

    /* EPUB without a declared cover reports unsupported. */
    snprintf(path, sizeof path, "%s/nocover.epub", base);
    check(write_epub_fixture(path, "<dc:title>No Cover</dc:title>"), "write epub without cover");
    check(mkt_cover_extract(path, "epub", &img) == MKT_ERR_UNSUPPORTED,
          "epub without cover is unsupported");

    /* DOCX thumbnail. */
    snprintf(path, sizeof path, "%s/thumb.docx", base);
    check(write_docx_thumb_fixture(path, jpg, jpg_size), "write docx thumbnail fixture");
    check(mkt_cover_extract(path, "docx", &img) == MKT_OK, "extract docx thumbnail");
    check(strcmp(img.ext, "jpg") == 0, "docx thumbnail is jpeg");
    mkt_cover_image_free(&img);

    /* DOCX without thumbnail. */
    snprintf(path, sizeof path, "%s/nothumb.docx", base);
    check(write_docx_fixture(path, "<cp:coreProperties xmlns:cp=\"x\" xmlns:dc=\"y\"><dc:title>No Thumb</dc:title></cp:coreProperties>", NULL),
          "write docx without thumbnail");
    check(mkt_cover_extract(path, "docx", &img) == MKT_ERR_UNSUPPORTED,
          "docx without thumbnail is unsupported");

    /* PDF page 1 image (JPEG stream). */
    snprintf(path, sizeof path, "%s/pdfimage.pdf", base);
    check(write_pdf_image_fixture(path, jpg_path), "write pdf image fixture");
    check(mkt_cover_extract(path, "pdf", &img) == MKT_OK, "extract pdf page image");
    check(strcmp(img.ext, "jpg") == 0 && img.width > 0 && img.height > 0,
          "pdf cover image is jpeg");
    mkt_cover_image_free(&img);

    /* PDF without a usable image. */
    snprintf(path, sizeof path, "%s/empty.pdf", base);
    check(write_pdf_empty_fixture(path), "write empty pdf fixture for cover");
    check(mkt_cover_extract(path, "pdf", &img) == MKT_ERR_UNSUPPORTED,
          "empty pdf has no extractable cover");

    /* DOC has no extracted cover; corrupt files fail cleanly. */
    snprintf(path, sizeof path, "%s/doccover.doc", base);
    check(write_doc_fixture(path), "write doc fixture for cover");
    check(mkt_cover_extract(path, "doc", &img) == MKT_ERR_UNSUPPORTED,
          "doc cover is unsupported");
    snprintf(path, sizeof path, "%s/corrupt.docz", base);
    check(write_text(path, "not an archive"), "write corrupt cover file");
    check(mkt_cover_extract(path, "epub", &img) != MKT_OK, "corrupt epub cover fails");
    check(mkt_cover_extract(path, "docx", &img) != MKT_OK, "corrupt docx cover fails");
    check(mkt_cover_extract(path, "pdf", &img) != MKT_OK, "corrupt pdf cover fails");

    /* Generated cover from title and author. */
    check(mkt_cover_generate("The Sand Book", "Jane Doe", &img), "generate cover");
    check(strcmp(img.ext, "jpg") == 0 && img.width == 600 && img.height == 900,
          "generated cover is 600x900 jpeg");
    check(mkt_image_identify(img.data, img.size, NULL, 0, NULL, NULL),
          "generated cover is a valid image");
    mkt_cover_image_free(&img);
    check(!mkt_cover_generate("", "Jane Doe", &img), "generated cover needs a title");

    free(png);
    free(jpg);
}

static void test_covers_scanner(const char *base) {
    char root[600], db_path[600], path[700];
    snprintf(root, sizeof root, "%s/coverlib", base);
    snprintf(db_path, sizeof db_path, "%s/coverlib.db", base);
    check(mkt_dir_create(root), "create cover library root");

    unsigned char rgb[16 * 12 * 3];
    fill_sample_rgb(rgb, 16, 12);
    unsigned char *png = NULL;
    size_t png_size = 0;
    check(mkt_image_encode_png(rgb, 16, 12, &png, &png_size), "encode library cover png");
    unsigned char *jpg = NULL;
    size_t jpg_size = 0;
    check(mkt_image_encode_jpeg(rgb, 16, 12, 85, &jpg, &jpg_size), "encode library cover jpeg");

    snprintf(path, sizeof path, "%s/withcover.epub", root);
    check(make_epub_cover_fixture(path, png, png_size, false), "write library epub cover");
    free(png);
    snprintf(path, sizeof path, "%s/thumb.docx", root);
    check(write_docx_thumb_fixture(path, jpg, jpg_size), "write library docx thumb");
    free(jpg);
    snprintf(path, sizeof path, "%s/plain.docx", root);
    check(write_docx_fixture(path,
        "<cp:coreProperties xmlns:cp=\"x\" xmlns:dc=\"y\">"
        "<dc:title>Plain Word</dc:title><dc:creator>Ann Writer</dc:creator>"
        "</cp:coreProperties>", NULL), "write library plain docx");
    snprintf(path, sizeof path, "%s/legacy.doc", root);
    check(write_doc_fixture(path), "write library doc for cover");
    snprintf(path, sizeof path, "%s/broken.epub", root);
    check(write_text(path, "not a zip"), "write library broken epub for cover");

    mkt_db db;
    check(mkt_db_open(&db, db_path) == MKT_OK, "open cover test db");
    check(mkt_migrate(&db, "test_metadata_tmp/backups") == MKT_OK, "migrate cover test db");
    check(mkt_library_set_root(&db, root) == MKT_OK, "set cover library root");

    mkt_scan_report rep;
    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK, "scan cover library");
    check(rep.files_found == 5 && rep.books_added == 5, "cover scan adds five books");
    check(rep.errors == 0, "cover failures are not scan errors");

    char cover_path[260], cover_kind[16];
    long long epub_id = book_id_for(&db, "withcover.epub");
    check(epub_id > 0, "cover epub has an id");
    check(mkt_repo_books_get_cover(&db, epub_id, cover_path, sizeof cover_path,
                                   cover_kind, sizeof cover_kind) == MKT_OK,
          "read epub cover row");
    check(strcmp(cover_kind, "extracted") == 0, "epub cover is extracted");
    char cover_abs[1400], thumb_abs[1400];
    check(mkt_cover_store_abs(cover_path, cover_abs, sizeof cover_abs) && file_exists_path(cover_abs),
          "extracted cover file exists in the cache");
    check(mkt_cover_store_thumb_abs(epub_id, thumb_abs, sizeof thumb_abs) && file_exists_path(thumb_abs),
          "extracted cover thumbnail exists");

    long long docx_id = book_id_for(&db, "thumb.docx");
    check(mkt_repo_books_get_cover(&db, docx_id, cover_path, sizeof cover_path,
                                   cover_kind, sizeof cover_kind) == MKT_OK &&
          strcmp(cover_kind, "extracted") == 0, "docx thumbnail is extracted");

    long long plain_id = book_id_for(&db, "plain.docx");
    check(mkt_repo_books_get_cover(&db, plain_id, cover_path, sizeof cover_path,
                                   cover_kind, sizeof cover_kind) == MKT_OK &&
          strcmp(cover_kind, "generated") == 0, "docx without thumbnail gets a generated cover");
    check(mkt_cover_store_abs(cover_path, cover_abs, sizeof cover_abs) && file_exists_path(cover_abs),
          "generated cover file exists");

    long long doc_id = book_id_for(&db, "legacy.doc");
    check(mkt_repo_books_get_cover(&db, doc_id, cover_path, sizeof cover_path,
                                   cover_kind, sizeof cover_kind) == MKT_OK &&
          strcmp(cover_kind, "generated") == 0, "doc gets a generated cover");
    long long broken_id = book_id_for(&db, "broken.epub");
    check(broken_id > 0 &&
          mkt_repo_books_get_cover(&db, broken_id, cover_path, sizeof cover_path,
                                   cover_kind, sizeof cover_kind) == MKT_OK &&
          strcmp(cover_kind, "generated") == 0, "broken book still indexed with generated cover");

    /* Custom cover overrides the generated one and survives rescans. */
    char custom_path[700];
    snprintf(custom_path, sizeof custom_path, "%s/custom.jpg", base);
    unsigned char custom_rgb[8 * 8 * 3];
    fill_sample_rgb(custom_rgb, 8, 8);
    unsigned char *custom_jpg = NULL;
    size_t custom_jpg_size = 0;
    check(mkt_image_encode_jpeg(custom_rgb, 8, 8, 90, &custom_jpg, &custom_jpg_size),
          "encode custom cover");
    check(write_bytes(custom_path, custom_jpg, custom_jpg_size), "write custom cover file");
    free(custom_jpg);

    check(mkt_book_set_custom_cover(&db, plain_id, custom_path) == MKT_OK,
          "set custom cover");
    char saved_path[260];
    check(mkt_repo_books_get_cover(&db, plain_id, saved_path, sizeof saved_path,
                                   cover_kind, sizeof cover_kind) == MKT_OK &&
          strcmp(cover_kind, "custom") == 0, "custom cover kind stored");
    check(mkt_cover_store_abs(saved_path, cover_abs, sizeof cover_abs) && file_exists_path(cover_abs),
          "custom cover copied into the cache");

    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK, "rescan unchanged with custom cover");
    check(mkt_repo_books_get_cover(&db, plain_id, cover_path, sizeof cover_path,
                                   cover_kind, sizeof cover_kind) == MKT_OK &&
          strcmp(cover_kind, "custom") == 0 && strcmp(cover_path, saved_path) == 0,
          "custom cover kept after unchanged rescan");

    /* Change the file on disk: the custom cover must still be kept. */
    snprintf(path, sizeof path, "%s/plain.docx", root);
    check(write_docx_fixture(path,
        "<cp:coreProperties xmlns:cp=\"x\" xmlns:dc=\"y\">"
        "<dc:title>Plain Word Changed Title</dc:title><dc:creator>Ann Writer</dc:creator>"
        "</cp:coreProperties>", NULL), "rewrite plain docx");
    check(mkt_scan_library(&db, root, NULL, &rep) == MKT_OK && rep.books_updated == 1,
          "rescan changed file with custom cover");
    check(mkt_repo_books_get_cover(&db, plain_id, cover_path, sizeof cover_path,
                                   cover_kind, sizeof cover_kind) == MKT_OK &&
          strcmp(cover_kind, "custom") == 0 && strcmp(cover_path, saved_path) == 0,
          "custom cover kept after changed rescan");

    /* An invalid image is rejected and the custom cover stays. */
    check(write_text(custom_path, "not an image"), "write invalid cover file");
    check(mkt_book_set_custom_cover(&db, plain_id, custom_path) != MKT_OK,
          "invalid cover image rejected");
    check(mkt_repo_books_get_cover(&db, plain_id, cover_path, sizeof cover_path,
                                   cover_kind, sizeof cover_kind) == MKT_OK &&
          strcmp(cover_kind, "custom") == 0 && strcmp(cover_path, saved_path) == 0,
          "invalid cover attempt keeps the previous cover");

    mkt_db_close(&db);
}

int main(void) {
    const char *base = "test_metadata_tmp";
    {
        char data_dir[512];
        snprintf(data_dir, sizeof data_dir, "%s/data", base);
#ifdef _WIN32
        _putenv_s("MAKTABATI_DATA_DIR", data_dir);
#else
        setenv("MAKTABATI_DATA_DIR", data_dir, 1);
#endif
    }
#ifdef _WIN32
    wchar_t base_w[512];
    MultiByteToWideChar(CP_UTF8, 0, base, -1, base_w, 512);
    remove_tree_w(base_w);
#endif
    check(mkt_dir_create(base), "create temp metadata folder");

    test_readers(base);
    test_scanner(base);
    test_covers_readers(base);
    test_covers_scanner(base);

    mkt_db db;
    (void)db;
#ifdef _WIN32
    if (!getenv("MKT_KEEP_TEST_TMP")) remove_tree_w(base_w);
#endif
    if (g_failures == 0) printf("test_metadata: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
