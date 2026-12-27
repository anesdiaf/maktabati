# Maktabati — Architecture and technical decisions (T01, confirmed)

Status: **decisions reviewed and confirmed by the user**. Nothing in this file is implemented yet.

## 1. Current baseline (T00)

- C99 desktop app on Windows with CUI v1.6.0 (Win32 backend, OpenGL with
  software fallback), fetched by `FetchContent` and pinned to tag `v1.6.0`.
- `main.c` is a CUI Hello World with an empty frame.
- Toolchain: MSVC 14.52 (Visual Studio 18 2026 generator), CMake 4.4.2, x64.
- No tests, no SQLite, no persistence, no source folders yet.

## 2. Source and module structure

Use the structure from `AGENTS.md`, adapted to a single C executable.

```
maktabati/
  CMakeLists.txt          app target, C99, /W4 (MSVC), CTest setup
  main.c                  thin entry: calls maktabati_app_run()
  src/
    app/                  lifecycle, app state, composition, settings load/save
      app.c, app.h, config.c, config.h, log.c, log.h
    ui/                   CUI views and reusable widgets; no SQL, no file I/O
      shell.c              sidebar + content area
      books_view.c        list / detailed list / grid
      book_details.c      details panel, notes, progress
      dialogs.c           confirm dialogs, import, metadata edit
      strings.c           centralized user-facing strings
    core/                 domain models and rules (no UI, no I/O)
      book.c, author.c, category.c, reading.c, paths.c, errors.c
    library/              filesystem work: scan, import, move, copy, collisions
      scanner.c, fileops.c, category_fs.c, library_root.c
    metadata/             format readers and cover extraction
      metadata.h          common interface
      pdf.c, epub.c, docx.c, doc.c, cover_gen.c, format.c
    search/               query building, ranking, filters
      search.c, query.c
    storage/              SQLite connection, migrations, repositories
      db.c, migrate.c, repo_books.c, repo_categories.c, repo_entities.c,
      repo_reading.c, repo_search.c
    reading/              reading status, lists, progress, notes logic
      progress.c, lists.c, notes.c
    platform/             OS integration: data paths, file dialogs, open/reveal
      data_dir.c, file_dialogs.c, open_file.c, win32_path.c
    util/                 small helpers: dynamic arrays, strings, UTF-8, hashing
  resources/              app icon, fonts if needed, notices
  tests/                  CTest executables + small fixtures
  third_party/            vendored single-file libraries (sqlite, stb)
    sqlite/, stb/, NOTICE.md
  docs/                   this file, dependency notes, user docs
```

Rules:
- UI code in `src/ui/` calls only interfaces from `core`, `storage`, `library`,
  `search`, `reading`. SQL lives only in `src/storage/`.
- Filesystem writes go through `src/library/fileops.c`. The DB is updated only
  after the filesystem operation succeeds.
- Every module has one header and small functions. Long operations run on a
  worker thread and report progress to the UI through a thread-safe queue.

### Concurrency model
- One UI thread (CUI frame loop).
- One storage/worker thread owns the single SQLite connection. Scans, metadata
  extraction, cover generation, and imports run in order on it.
- The worker posts results and progress messages to a lock-free or mutex queue.
  The UI polls the queue each frame and requests a CUI wakeup when work is
  pending. This keeps SQLite single-threaded and the UI responsive.

### Build settings
- `CMAKE_C_STANDARD 99`, `CMAKE_C_STANDARD_REQUIRED ON`.
- `maktabati` gets `/W4` on MSVC (and `-Wall -Wextra` elsewhere), `_CRT_SECURE_NO_WARNINGS`.
- `enable_testing()` plus CTest targets in `tests/`.

## 3. Dependencies

Keep FetchContent for multi-file projects. Vendor single-file libraries in
`third_party/` with a notice file. Pin every version.

| Need | Choice | License | Status / notes |
|---|---|---|---|
| UI | CUI v1.6.0 (existing) | MIT | Pinned tag, already fetched. |
| Database + FTS5 | SQLite amalgamation 3.55.0, **vendored in the repo** at `third_party/sqlite/` (D2) | Public domain | Compile with `SQLITE_ENABLE_FTS5`, `SQLITE_THREADSAFE=1`, `SQLITE_DQS=0`, `SQLITE_DEFAULT_FOREIGN_KEYS=1`. ~2.9 MB zip, two files. Reproducible, no configure step. |
| ZIP (EPUB, DOCX) | miniz 3.1.2, FetchContent git tag | MIT | Single C library, active (2026-07). Reads zip central directory and entries. No encryption support needed. |
| XML (EPUB OPF, DOCX core/app props) | Expat 2.11.0, FetchContent git tag `R_2_11_0` | MIT | Streaming C99 parser, active, security fixes in 2.11.0. |
| Image decode / thumbnail | stb_image + stb_image_write + stb_image_resize2, vendored | MIT / public domain | Used off the UI thread for covers and thumbnails. CUI's own `cui_image_load` works only inside a frame, so it cannot be used by the worker. |
| PDF metadata | **pdfio 1.6.7** (D1, chosen) | Apache-2.0 (with LLVM exception) | Active (Nov 2026), C, small. Reads Info dict, XMP-ish fields, page objects and streams. Does **not** render pages. Needs zlib. |
| Deflate for pdfio | zlib 1.3.1, FetchContent pinned tag `v1.3.1` | zlib license (permissive) | Required by pdfio (`zlib.h`, link `z`). Small, stable, widely used. CMake downloads it at configure time, like CUI. The user provides nothing. If the configure has no network, the user can point `FETCHCONTENT_SOURCE_DIR_ZLIB` at a local zlib 1.3.1 source folder. |
| DOC metadata | Own minimal OLE2 compound-file + SummaryInformation reader in `src/metadata/doc.c` behind the common metadata interface (D3, chosen) | Project code | Read-only, no macros or scripts executed. Fails gracefully to "no metadata". Can be replaced by a richer library later without changing callers. |
| PDF alternative | MuPDF 1.28.x | AGPL-3.0 or commercial | Best metadata + real first-page rendering for covers. AGPL forces the whole app to be AGPL-3.0. |

Rejected or not chosen now:
- Poppler: GPL-2/3, weak native Windows build support.
- PDFium: BSD, but a large C++ build with GN; does not fit a small C project.
- libzip: BSD-3, heavier than miniz for read-only ZIP.
- libgsf: LGPL, only for legacy `.doc` metadata.

### Confirmed decisions (D1–D4)

- **D1 — PDF library: pdfio 1.6.7 (Apache-2.0).** Reads title, author,
  subject, keywords, dates, page count. For covers, try the page `/Thumb`
  image or the first embedded image (JPEG/PNG) of page 1; otherwise use the
  generated title cover. No rendered first-page preview for PDFs without an
  embedded image; this limit is documented.
- **D2 — SQLite delivery: vendor the official amalgamation 3.55.0** in
  `third_party/sqlite/` (`sqlite3.c`, `sqlite3.h`, plus the upstream notice).
- **D3 — DOC metadata: own minimal OLE2 + SummaryInformation reader**, kept
  behind the common `metadata` interface so a richer library can replace it
  later without changing callers. Metadata read/edit is a core feature, so the
  interface exposes per-field values, per-field sources, and a writer hook
  (writing back to files stays off until a dedicated task approves it).
- **D4 — Categories: nested folders, unlimited in the model but capped at
  20 levels** (root children are level 1). Sub-folders of a category are
  sub-categories. The cap applies to scan, create, and rename operations and
  is tested.
- **Project license: MITNC-1.0** (https://github.com/the-shop/mitnc,
  `LicenseRef-MITNC-1.0`). MIT-style terms for everyone except Anthropic, PBC.
  The `LICENSE` file is added in T26 with `Copyright (c) 2026 Anes Diaf`.
  MITNC-1.0 is open source with one exclusion: Anthropic, PBC. The user
  reviewed this and confirmed it. Third-party notices stay intact.
- **Data folder: `%LOCALAPPDATA%\Maktabati\` on Windows**, as listed in
  section 4; confirmed by the user.

## 4. App data, database, and cache locations

All app-managed data lives outside the library root. The user's documents are
never stored there. Override for tests/portable use: env var
`MAKTABATI_DATA_DIR`.

| OS | Data (DB, settings, logs, backups) | Cache (thumbnails) |
|---|---|---|
| Windows | `%LOCALAPPDATA%\Maktabati\` | same folder (`thumbs\`) |
| macOS | `~/Library/Application Support/Maktabati/` | `~/Library/Caches/Maktabati/` |
| Linux/BSD | `$XDG_DATA_HOME/maktabati/` or `~/.local/share/maktabati/` | `$XDG_CACHE_HOME/maktabati/` or `~/.cache/maktabati/` |

Layout under the data folder:
```
maktabati.db      SQLite database
covers/           extracted and user-selected covers (kept on rescan)
thumbs/           generated thumbnails; safe to delete, rebuilt on demand
logs/             maktabati.log (rotating, small)
backups/          dated copies of maktabati.db made before migrations
```

Backup/recovery: before each schema migration, copy `maktabati.db` to
`backups/maktabati-<version>-<date>.db` with SQLite's backup API or
`VACUUM INTO`. A settings action in T21 exposes "Backup database".

Confirmed by the user: `%LOCALAPPDATA%\Maktabati\` on Windows.

## 5. Library root and category model

- The user picks one **library root** folder. It is stored in `settings`
  (`library_root`, UTF-8 absolute path).
- A **category is a real directory** under the root. Categories store
  `rel_path` relative to the root with `/` separators (for example `Fiction`,
  `Fiction/Sci-Fi`). Nested folders are sub-categories at any depth up to
  **20 levels** (D4); level 1 is a direct child of the root. Scan, create, and
  rename reject paths deeper than the limit with a clear message. Deeper
  folders found during a scan are reported as errors, not indexed as
  categories.
- The root itself is the "uncategorized" area (`category_id IS NULL`).
- A **book** record stores `rel_path` = category `rel_path` + `filename`.
  The absolute path is always derived, never stored, so moving the root or
  the machine does not break records.
- Windows comparisons use a lowercase key column; Linux keeps case.
- Symlinks/junctions/reparse points are not followed during scan or file ops.
- Only `.pdf`, `.doc`, `.docx`, `.epub` are indexed (case-insensitive).
- **File operation order:** validate path inside root -> check collisions ->
  do filesystem operation (copy to temp name, then rename where possible) ->
  update DB in one transaction -> on failure, report and reconcile on next scan.
- **Collisions:** never overwrite. Offer cancel, keep both with a safe name
  (`name (2).ext`), or explicit replace after confirmation.
- **Category rename:** rename directory first, then update category and book
  paths in one transaction. If the DB update fails, report and reconcile.
- **Category delete:** only allowed when the folder is empty. If it contains
  files, explain that books must be moved or removed first. Never delete book
  files silently.
- **Remove from library** deletes only DB rows and cached cover. Deleting the
  file itself is a separate action with its own confirmation.

## 6. SQLite schema (high level)

Migrations from the start:
- `schema_migrations(version INTEGER PRIMARY KEY, applied_at TEXT NOT NULL)`.
- Migrations are an ordered array of SQL scripts in `src/storage/migrate.c`.
  Each migration runs in one transaction. `PRAGMA user_version` mirrors the
  highest applied version. Re-running is safe.
- `PRAGMA foreign_keys = ON`, journal mode WAL, `synchronous = NORMAL`.

Tables (main columns only):

| Table | Purpose / key columns |
|---|---|
| `settings` | `key TEXT PRIMARY KEY, value TEXT` — library root, view mode, window placement, etc. |
| `categories` | `id, parent_id, name, rel_path UNIQUE, rel_path_key UNIQUE, created_at, updated_at` |
| `books` | `id, category_id, filename, rel_path UNIQUE, rel_path_key UNIQUE, format, file_size, mtime_ns, content_hash, missing_at, added_at, updated_at, last_opened_at, title, title_source, publisher_id, pub_year, country, language, identifiers, description, raw_metadata, cover_path, cover_kind, metadata_checked_at, hidden, user_fields` |
| `authors` | `id, name, name_key UNIQUE COLLATE NOCASE` |
| `book_authors` | `book_id, author_id, position`, PK `(book_id, author_id)` |
| `publishers` | `id, name, name_key UNIQUE COLLATE NOCASE` |
| `tags` | `id, name, name_key UNIQUE COLLATE NOCASE` |
| `book_tags` | `book_id, tag_id`, PK `(book_id, tag_id)` |
| `collections` | `id, name, name_key UNIQUE, description, created_at` |
| `collection_books` | `collection_id, book_id, added_at`, PK `(collection_id, book_id)` |
| `reading_lists` | `id, name, name_key UNIQUE, description, created_at` |
| `reading_list_books` | `list_id, book_id, position, priority, added_at`, PK `(list_id, book_id)` |
| `reading_progress` | `book_id PRIMARY KEY, status, position_kind, page, total_pages, chapter, percent, started_at, last_read_at, completed_at` |
| `notes` | `id, book_id, title, body, page, chapter, position_label, created_at, updated_at` |
| `scan_errors` | `id, rel_path, message, occurred_at` |
| `books_fts` | FTS5 virtual table: `title, filename, authors, publisher, tags, category, description, identifiers, country, year`, `rowid = books.id` |

- `title_source` and other `*_source` markers record whether a value came from
  the document, the user, or the filename. Missing values stay NULL.
- Indexes: `books(category_id)`, `books(format)`, `books(pub_year)`,
  `books(country)`, `books(title_key)`, `books(rel_path_key)`,
  `book_authors(author_id)`, `book_tags(tag_id)`, `collection_books(book_id)`,
  `reading_progress(status)`, `notes(book_id)`.
- `books_fts` is created by migration v4 at runtime when FTS5 is available.
  It is kept in sync by `AFTER INSERT/UPDATE/DELETE` triggers on `books`,
  `book_authors`, `book_tags`, `collection_books`, and the name/path columns
  of `authors`, `publishers`, `tags`, `categories`, and `collections`. Because
  the triggers write to the same tables, no repository code can forget to
  reindex. The triggers are SQL-side, so a manual SQL edit is also indexed.
  The table uses the `unicode61 remove_diacritics 2` tokenizer with prefix
  indexes for 2 and 3 characters. If SQLite is built without FTS5, migration
  v4 creates no index and skips the triggers; search then uses the LIKE
  fallback documented in section 7.

## 7. Search design

- **FTS5 is available.** The local SQLite 3.53.4 reports `ENABLE_FTS5`, and
  the vendored amalgamation 3.55.0 will be built with `SQLITE_ENABLE_FTS5`,
  so FTS5 is guaranteed in every build of the app.
- Search over title, filename, authors, publisher, tags, category,
  description, identifiers, year, country.
- Query strategy: tokenize user input, build `MATCH` with quoted terms and
  `prefix` (`term*`) for partial matching. Every token must match (AND), but
  each token may match any indexed field. Single-token queries of 1–2 Unicode
  characters use `LIKE '%x%'` on the same fields, because FTS prefix terms
  cannot find a substring inside a word.
- Ranking: exact title match first, then FTS5 `bm25()` with column weights
  title 10, authors 6, tags 5, filename 3, publisher 2, identifiers 2,
  collection 2, category 1.5, country 1.5, description 1, year 1. Ties sort
  by title, filename, then id.
- Filters are SQL conditions on the base tables, combined with FTS rowid
  joins. All values use bound parameters. No SQL string concatenation with
  user input.
- All queries are written once in `src/search/` and run through prepared
  statements in `src/storage/repo_search.c`.
- Fallback: if a build ever lacks FTS5, `LIKE`-based search on the same
  fields is used. Documented and tested.
- Debounce: ~120–150 ms on the UI input; queries are cheap on indexed tables.
- Arabic/Unicode: `unicode61` treats Arabic letters as token characters and
  they are searchable and tested. In the checked SQLite version, `unicode61`
  does not fold Arabic harakat and does not normalize hamza forms, so queries
  must match the written form without diacritics. Diacritic and hamza
  normalization and RTL display are deferred to T24.
- Performance: measured by `test_search` (Release build, MSVC, Windows
design workstation, 8,000 synthetic books with authors, publishers, tags,
collections, progress, and 16 categories). Inserting and indexing the rows
once in one transaction took about 4.9 s, which is setup time, not search
cost. Search and filter timings on the same database (single run, `clock()`):

  | Query | Result rows | Method | Time |
  |---|---|---|---|
  | `alpha` (common title word) | 1000 | FTS5 | 7 ms |
  | `Title 1234` (two tokens) | 1 | FTS5 | 2 ms |
  | `Author A00042` | 40 | FTS5 | 1 ms |
  | `Publisher P00007` | 160 | FTS5 | 3 ms |
  | `keyword0042` (description) | 1 | FTS5 | under 1 ms |
  | `delta` + format filter | 1000 | FTS5 | 8 ms |
  | author filter only | 40 | SQL | 5 ms |
  | format + year filter only | 57 | SQL | 1 ms |
  | two-character query `al` | 2400 | LIKE | 26 ms |
  | `alpha` after dropping FTS5 | 1000 | LIKE fallback | 21 ms |
  | `delta` + format after dropping FTS5 | 1000 | LIKE fallback | 11 ms |

  Measured numbers vary by machine; the test prints fresh timings on every
  run and fails only on wrong results, not on a fixed time threshold.

- The Library search box is a focusable app canvas, not CUI's built-in text
  field. Its paint callback draws the value with CUI's static shaping, so
  Arabic letters join and read right-to-left inside the field, with a caret,
  selection highlight, search icon, and clear button. An app input hook edits
  `search_text` (typing, selection, copy/cut/paste, arrows, Home/End,
  Backspace/Delete, Enter to apply) while the field has focus. Other app
  shortcuts are ignored while the search field has focus. Tests cover Arabic
  text set through the shell API and typed through the input hook.

## 8. Document metadata and covers

- One interface: `metadata_read(path, format, out)` returns fields with a
  source flag per field; failures are per-file and never stop a scan.
- Format readers:
  - **EPUB:** miniz + Expat. Read `META-INF/container.xml` -> OPF -> metadata
    (dc:title, dc:creator, dc:publisher, dc:date, dc:language, dc:identifier,
    dc:description, dc:subject) and the declared cover image (`cover-image`
    property or `meta name="cover"`).
  - **DOCX:** miniz + Expat. Read `docProps/core.xml` and `docProps/app.xml`;
    cover from `docProps/thumbnail.jpeg` when present, else generated cover.
  - **PDF:** pdfio (D1). Info dictionary title/author/subject/keywords/dates,
    page count; cover from `/Thumb` or page 1 embedded image, else generated.
  - **DOC:** own OLE2/SummaryInformation reader (D3). Title/author/subject/
    last-saved time when present; no cover from the file -> generated cover.
    It implements the same `metadata` interface as the other formats, so it
    can be swapped for a stronger reader without changing callers.
- **Metadata interface:** one reader/writer interface per format, with a
    format registry. Each field returns `{ value, source }` where source is
    `document`, `user`, or `filename`. A write-back function is declared but
    disabled until a dedicated task approves writing into files.
- Generated cover: rendered in the app (title + optional author text) into the
  `covers/` cache. Custom user covers are marked `cover_kind = custom` and are
  never replaced by rescans.
- Extraction runs on the worker thread. Untrusted input limits: max entry
  size, max decompressed size, max XML depth/size, timeouts per file. No
  macros, scripts, or active content are executed.
- Unchanged files (same path, size, mtime) skip extraction.

## 9. Testing plan

- CTest with small C test executables, no external test framework:
  - `test_core` — paths, normalization, progress math, query parsing.
  - `test_storage` — migrations on clean and repeated runs, FK enforcement,
    transactions, repository behavior.
  - `test_library` — scan/import/move/copy/collision/missing using temp dirs.
  - `test_metadata` — small fixtures per format, plus corrupt/encrypted files.
  - `test_search` — filters, Unicode, punctuation, ranking, 8,000-row benchmark.
- Fixtures are generated or tiny checked-in sample files (no large binaries).
- Manual UI check for user-visible features when the environment permits.

## 10. Localization and RTL/LTR architecture

The app UI is built in English first and will later get a full Arabic UI.
The user picks the interface language in Settings (T24). Design rules now so
T24 is a translation and direction switch, not a rewrite.

- **String catalog:** every user-facing string goes through `src/ui/strings.c`
  with stable string IDs. English is the first catalog; Arabic is a second
  catalog in the same table. No user-facing text is hard-coded in views, and
  no English text is stored as a database key or business identifier.
- **Language setting:** `settings` stores `ui_language` (`en`, later `ar`).
  Changing it in Settings rebuilds the active string catalog and direction.
- **Direction at runtime:** the app sets `CUI_DIRECTION_LTR` or
  `CUI_DIRECTION_RTL` on the CUI context (`cui_ctx_desc.direction`) and on
  content containers. CUI v1.6.0 mirrors rows, columns, grids, padding,
  alignment, switches, progress fills, directional icons, and scrolling under
  RTL. Use logical alignment (`CUI_TEXT_START` / `CUI_TEXT_END`), never
  physical `LEFT` / `RIGHT`, except for content that must stay LTR (numbers,
  dates, file paths, code).
- **Brand:** `مكتبتي` stays the brand in both languages.
- **Arabic shaping:** CUI has an optional build flag `CUI_TEXT_SHAPING=ON`
  for static Arabic-script shaping and Unicode bidi. It is off by default and
  experimental. Enable it in T24 with a trusted Arabic font (for example
  Vazirmatn, OFL, or the system Tahoma with a documented fallback). CUI's
  embedded Latin fonts do not cover Arabic.
- **Known CUI limits to design around:** text fields keep LTR editing, cursor,
  and selection; RTL editing and IME are not supported. Directional layout,
  labels, lists, and static text do mirror.
- **Layout rule:** never bake in physical left/right positions for content.
  Use CUI layout containers and logical start/end alignment so the RTL switch
  works. Release notes and help text list any remaining LTR-only areas.

## 10b. Metadata extraction implementation (T09)

- `src/metadata/` holds the format readers behind `mkt_metadata_read`:
  `pdf.c` (pdfio), `docx.c` and `epub.c` (miniz + Expat), `doc.c` (own
  minimal OLE2 SummaryInformation reader).
- Each reader sets only values found in the file. Missing fields stay empty
  and are stored as `NULL`. `title_source` is `document` only when the title
  came from the file; `raw_metadata` keeps a JSON object of raw extracted
  values. Publication year is never taken from PDF creation dates.
- Size limits: EPUB container 1 MB, EPUB OPF and DOCX XML 4 MB, OLE/DOC
  property stream 2 MB, small zip entries are checked before extraction.
  Failures are logged per file and marked by `metadata_checked_at` so
  unchanged broken files are not retried on every scan.
- Scans extract metadata for new files, changed files (size or mtime
  changed), and rows whose `metadata_checked_at` is still NULL. Unchanged
  checked files skip metadata reading. Fields edited in the app (see 10e) are
  preserved when extraction runs again.
- On Windows, pdfio opens files with the ANSI `open()` call. Non-ASCII PDF
  paths use the 8.3 short path first, then a temporary ASCII-name copy that is
  deleted after reading. If neither works, the file is reported as unread.

## 10c. Cover extraction, generated covers, and custom covers (T10)

- Extraction readers live in `src/metadata/cover.c` behind `mkt_cover_extract`:
  - **EPUB:** container -> OPF manifest. Uses the declared `cover-image`
    property item, or the EPUB 2 `<meta name="cover">` item. The href is
    resolved relative to the OPF folder and percent-decoded.
  - **DOCX:** `docProps/thumbnail.jpeg` (or `.jpg`) when present.
  - **PDF:** `/Thumb`, else an image XObject in page 1 resources. Supports
    JPEG (`DCTDecode`) and 8-bit RGB/Gray `FlateDecode` images, including
    PNG/TIFF predictors. Encrypted PDFs and other filters are skipped and use
    the generated cover. There is no full first-page rendering in this
    phase (pdfio does not render pages).
  - **DOC:** no embedded cover extraction -> generated cover.
- Generated covers (`src/metadata/cover_gen.c`): 600x900 JPEG with a
  deterministic palette, wrapped title and optional author text drawn with a
  system font (stb_truetype). Non-Latin text uses the font's glyphs without
  shaping; full Arabic shaping and RTL come with localization (T24).
- Cache (`src/library/cover_store.c`) under the app data folder:
  `covers/book-<id>.<jpg|png>` holds the extracted, generated or custom cover;
  `thumbs/book-<id>.jpg` is a 240x360 fit thumbnail. The database stores
  `cover_path` relative to the data folder and `cover_kind` as `extracted`,
  `generated` or `custom`.
- The scan worker extracts or generates covers for new files, changed files,
  and records with no cover yet. A `custom` cover is never replaced by a scan.
  Cover failures are logged and never stop indexing or remove a record.
- Users set a custom cover from the book details dialog ("Change Cover...").
  The chosen JPEG/PNG is validated, copied into `covers/`, and the source
  image is only read. The card shows the thumbnail and a cover-source badge.
- Limits: cover bytes <= 8 MB, PDF image pixels <= 40M, decode failures fall
  back to the generated cover. Tests cover extraction for each format,
  generated covers, cache files, custom-cover persistence across rescans, and
  invalid image rejection.

## 10d. Book cards, cover grid, and book details dialog

- `src/ui/book_card.c` is the reusable book card. It shows the cover (or a
translated "No cover" placeholder), title (file name when the document has no
title), first author (or "No author listed"), format badge, and missing-file
badge. `mkt_book_card_body(..., grid = false)` is the compact card layout.
`mkt_book_card` is a custom CUI component: a `cui_canvas` whose painter draws
the rounded surface, cover, title, author, badges, selected border, and focus
ring with the public draw API. Paint data and strings live in frame memory;
hover, focus, and press animations use `cui_animate_spring`; and the canvas is
a `.focusable = true` Tab stop, so Enter and Space activate it like a button.
The canvas reserves 4 points around the card so the focus ring and the 0.98
press scale stay inside its clip rectangle. The grid uses a 4 point gap to keep
the visual 12 point spacing between cards.
- The shell's Library and category page results use `mkt_book_row` (see 10f);
  `mkt_book_card` remains a reusable card component covered by `test_book_card`.
  Clicking or keyboard-activating a Library row opens the details dialog.
- `src/ui/cover_cache.c` keeps up to 96 cover textures for cards and the
details dialog. It loads the cached thumbnail first, falls back to the full
cover, and marks itself dirty when the library, scan results, or a custom
cover change. It never evicts a texture that was used in the current frame.
- `mkt_repo_books_get_details` loads all stored fields for one book, including
ordered authors from `book_authors`. The details dialog (`MKT_DIALOG_BOOK_DETAILS`)
shows the cover, title, authors, publisher, year, country, language,
identifiers, description, format, category, file name, relative location,
cover source, and file status. Missing values show "Not available"; no value
is inferred or fabricated. Each metadata field carries a source badge
("From the book", "Edited in app", "Cleared in app" or "From the file name")
and a note explains that app metadata is separate from the document file.
- The details dialog also contains the **Actions** section: Open, Show in Folder,
  Copy, Cut, Change Cover, a destination selector with Move Here and Paste Here,
  Remove from Library, and Delete File. The section replaces the former
  standalone selected-book/actions card; a card or row click just opens the
  details modal. Move, Paste, and
  Change Cover run after the dialog frame. Status and error messages appear at
  the top of the dialog. Remove and Delete open their confirmation dialogs, and
  cancelling or pressing Escape returns to the details dialog.
- T12 supersedes the original limits of this step: the Library page shows a
  fixed virtualized simple results list, while the Categories page owns the
  Grid and List category views with a persisted preference (see 10f).

## 10e. Book metadata editing (T11)

- Schema v3 adds `books.user_fields INTEGER NOT NULL DEFAULT 0`, a bitmask
  (`mkt_book_field`) marking which fields the user edited in the app: title,
  authors, publisher, year, country, language, identifiers, description.
- `mkt_repo_books_update_app_metadata` saves all supported fields in one
  transaction. Values are trimmed; authors are entered comma-separated, and
  empty entries are skipped. Only fields whose value changed are marked in
  `user_fields` (an explicit clear marks the field too). Invalid years
  (outside 1..9999; empty clears the year) and unknown books leave the record
  unchanged. Source document files are never opened for writing.
- Authors and publishers are created or reused by case-insensitive name key
  (`authors.name_key`, `publishers.name_key` COLLATE NOCASE), so the same
  entity is shared across books instead of duplicated.
- `mkt_repo_books_set_metadata` (scan extraction) skips every field marked in
  `user_fields`: edited values and explicit clears survive rescans. Unedited
  fields continue to follow the document metadata. `title_source = 'user'`
  remains the marker for app-edited titles.
- The details dialog's "Edit Metadata..." button opens
  `MKT_DIALOG_EDIT_METADATA`, built from CUI inputs and a text area with
  translated labels, hints, validation error, Cancel, and Save Changes. After
  a save the library and details reload; failures keep the editor open with a
  translated message. Tests cover migration v3, edit persistence across a
  database reopen, entity reuse, explicit clears, rescan protection, invalid
  input, and the shell open/validate/save flow.
- **Arabic/RTL values in the editor:** CUI v1.6.0 with `CUI_TEXT_SHAPING=ON`
  shapes static text only; text fields and text areas intentionally draw
  unshaped glyphs while editing and have no RTL editing support (see
  `build/_deps/cui-src/docs/integration.md`). The editor therefore renders a
  right-to-left metadata value as shaped static text (direction chosen from
  the first strong character) with an Edit button and activation on click or
  keyboard. Choosing edit swaps in the CUI text field/area and shows a live
  shaped preview underneath; leaving the field (Escape/Tab/blur) returns to
  the shaped display. Latin values continue to use plain text fields. The
  focused field itself still shows CUI's isolated unshaped glyphs; full RTL
  field editing and UI localization remain T24 work. The shell regression
  test saves Arabic metadata and checks display mode, activation, the shaped
  preview, and Escape handling.
- `mkt_ui_init_fonts` loads a system font with Arabic glyphs (Segoe UI,
  Arial, or Tahoma when present) for static text; the bundled Latin fonts do
  not contain Arabic glyphs.

## 10f. Library search/list, sorting, and Categories views (T12)

- **Library page:** keeps the dashboard, scan card, and the T13 search section
  (debounced search field, Filters popover, active filter chips, result count,
  and Clear all) followed by one fixed simple results list. There is no book
  view switcher on the Library page. A toolbar above the list holds the sort
  field `cui_select` (Title, Author, Year, Date Added, File Name; Relevance
  while searching), an ascending / descending icon toggle, and the active-book
  actions menu; it wraps on narrow windows.
- **Categories page views:** the Categories page has a `cui_segmented`
  `categories-view` switcher with icons: **Grid** (category tiles, the
  default) and **List** (folder tree). The resource-heavy Board (kanban) view
  was removed. Category actions (Open category, New, Rename, Delete) live in
  each card's or list node's context menu instead of a separate action card;
  the message row, clipboard paste card, and view switcher stay above the
  active view.
- **Saved view:** the selected Categories view is stored in the `settings`
  table under `categories_view` (`grid` or `list`).
  `mkt_shell_state_init` loads it; a missing, unknown, or legacy `board` value
  falls back to Grid. `mkt_shell_set_categories_view` switches the in-memory
  view and saves it; if saving fails the view still switches for the session
  and a translated error is shown. The older `library_view` setting is no
  longer used. Sort field and direction are in-memory session state and are
  not persisted.
- **Sorting:** `mkt_repo_books_list_all` returns publisher name, publication
  year, and `added_at` in addition to the existing fields. The shell keeps
  `books` in database order and sorts a permutation array, `book_order`, with a
  stable bottom-up merge sort. String comparisons are case-insensitive for
  ASCII; books without an author, year, or added time sort last in either
  direction; ties keep database order. `mkt_shell_book_in_order`
  exposes the sorted sequence to tests. Changing the sort resets the Library
  list scroll.
- **Simple results list:** `mkt_book_row` in `src/ui/book_card.c` is a custom
  focusable canvas row. It paints a thumbnail cover (or placeholder), title
  with ellipsis, author (or "No author listed"), format badge, an amber
  "Missing" badge when the file is missing, a hover/selected border, a focus
  ring, and Enter/Space activation. `MKT_BOOK_ROW_COMPACT_HEIGHT` is 56 points;
  the row component still supports a detailed mode for tests and future use.
- **Grid:** a responsive `cui_box` grid (`CUI_GRID`, up to 4 columns) of
  category tiles for Uncategorized and **main categories only** (direct child
  folders of the root). Each tile shows a folder icon, the category name, and
  its book count (including sub-categories). Clicking the card itself or its
  **Open category** button navigates to that category's page; sub-categories
  are not listed at the top level. Each tile's controls live in their own
  `cui_push_id_int` scope so the repeated button label produces distinct ids
  and hover/focus state is not shared between tiles. Tiles and tree nodes
  built in the last frame are counted in `built_categories`.
- **Category card context menu:** right-clicking a category tile surface or its
  **Open category** button opens a `cui_context_menu` for that card with
  **Open category**, **New sub-category** (sets the card as the parent for the
  New Category dialog), **Rename**, and **Delete** (danger). Uncategorized
  (id 0) is not a folder, so it offers **New Category** at the library root and
  disables Rename/Delete. The same menu is available on the category page's
  sub-category cards and on every Categories List tree node, including nested
  sub-categories and Uncategorized. On list nodes the menu is anchored right
  after `cui_tree_begin` (before children are rendered) so it targets that
  node's row. Choosing an action selects that category and then runs the
  existing category page or dialog flow. Opening the menu itself changes
  nothing; folder or file changes happen only when an action is chosen and
  confirmed through its dialog.
- **List:** the existing tree card with an Uncategorized root, expandable
  category nodes, book counts in each label (`MainA (11)`), selection, and the
  uncategorized count note. Stable node ids use `###category-<id>`. Tree nodes
  open the category card context menu on right-click; a left click still
  selects the category used by the clipboard paste card.
- **Category counts:** `cat_counts` is rebuilt from the whole indexed
  catalogue during `mkt_shell_refresh_library`, never from the filtered or
  searched `books` list. Entry 0 counts Uncategorized books (directly in the
  library root); every `cats[i]` entry counts all books in that category and
  its sub-categories. Categories Grid tiles, Categories List labels, and the
  category page therefore show the same totals, and searching or filtering
  does not change them.
- **Virtualization:** the fixed Library list uses `cui_virtual_list` with the
  visible row range (`first..last`, including CUI's two-row overscan), so frame
  work is bounded by viewport rows rather than library size. Its browser area
  sits inside the library page scroll at a definite height (`viewport height -
  140`, clamped to 360..900 points); the inner virtual list scrolls itself and
  the page scroll still reaches the search section above.
- **States:** while the initial scan runs and no books are loaded, the Library
  shows five skeleton rows inside a dithered `cui_skeleton_group`. With a
  valid root and zero books it shows a `cui_empty_state` with a Scan Library
  action. If `mkt_repo_books_list_all` fails, `book_load_failed` is set and an
  error state with a Retry button calls `mkt_shell_refresh_library`. The
  shell exposes `browser_state`, `built_books` (rows/cards built in the last
  frame), and `built_categories` (category tiles/tree nodes built) for tests.
- **Tests:** `tests/test_shell.c` inserts 600 synthetic catalogue rows into the
  temporary database and checks sorting (filename/date asc/desc, year with
  unknowns last, author, title), fixed Library list rendering with bounded
  `built_books`, Categories Grid/List switching and persistence across a
  shell restart, a legacy saved `board` preference falling back to Grid,
  whole-library category counts staying unchanged while a Library search is
  active, category tile/node counts, removal of the Categories action card,
  grid and list node context menus (including nested and Uncategorized nodes),
  an empty database as a real query/save failure with error-state rendering
  and recovery, and the empty state.
  `test_book_card.c` covers the row component's layout, painting, click,
  focus, Enter activation, and ellipsis. Optional screenshot env vars:
  `MKT_SHELL_LIBRARY_SHOT`, `MKT_SHELL_CATEGORIES_GRID_SHOT`,
  `MKT_SHELL_CATEGORIES_PAGE_SHOT`, `MKT_SHELL_CATEGORY_LIST_CONTEXT_MENU_SHOT`,
  `MKT_SHELL_ERROR_SHOT`, `MKT_SHELL_EMPTY_SHOT`, `MKT_BOOK_ROW_SHOT`.
- **Limits:** the sort preference is not persisted; the loading state only
  applies to the empty initial scan, since a populated library keeps its
  current rows visible while scanning.

## 10g. Contextual actions and keyboard usability (T14)

- **Book context menus:** Library result rows and category page rows call
  `book_context_menu`, which uses CUI's `cui_context_menu` on the row under
  the pointer. Right-click opens a menu for that book with:
  Open, Show in Folder, Edit Metadata..., Change Cover..., Copy, Cut,
  Paste Here, Move to..., Remove from Library..., and Delete File... . The
  destructive Delete File item uses CUI's danger style and opens the existing
  confirmation dialog. Remove from Library also keeps its confirmation and
  never deletes the file.
- **Paste Here** copies or moves the app clipboard book into the folder of the
  book that was right-clicked (its category, or the library root when it is
  uncategorized). **Move to...** opens the new `MKT_DIALOG_MOVE_BOOK` dialog,
  which shows a destination `cui_select` (root plus every category) and a
  Move Here button. The dialog calls the same `begin_book_op` path as details
  moves, so collision and error handling are shared.
- **Toolbar actions menu:** The Library toolbar has an ellipsis
  `cui_menu` labelled "Book actions". It is enabled when a library book has
  keyboard focus or was last clicked, and exposes the same action list as the
  context menu, giving keyboard/menu users the same move, copy, cut, paste,
  and remove actions as the mouse context menu.
- **Keyboard shortcuts:** On the Library page, when no dialog is open and no
  text field has keyboard focus, shortcuts act on `focused_book_id`: `F2` or
  `Ctrl+E` opens metadata editing, `Ctrl+M` opens the Move Book dialog,
  `Ctrl+C` copies, `Ctrl+X` cuts, `Ctrl+V` pastes into the focused book's
  folder, `Delete` opens the Remove from Library confirmation, and
  `Shift+Delete` opens the Delete File confirmation. Menu items show the same
  shortcut hints.
- **Feedback:** Copy, cut, move, copy-to-destination, remove, delete, metadata
  save, and cover change reuse the existing translated status messages in
  `state->message`; failures show translated error messages.
- **Deferred actions:** Tag and collection actions from the task list need
  the tag and collection features from T15 and T16, so they are not shown
  until the data model and UI for them exist.
- **Tests:** `tests/test_shell.c` checks the focused-book shortcuts: copy, cut,
  Move Book dialog open/cancel, remove confirmation open/cancel, delete-file
  confirmation open/cancel, and F2 metadata editing. Optional screenshots:
  `MKT_SHELL_MOVE_SHOT` and `MKT_SHELL_REMOVE_SHOT`.

## 10h. Category page

- **Open:** clicking a Categories Grid card, its **Open category** button, or
  choosing **Open category** from a Categories List node's context menu opens
  the category page in the Categories page, so the Categories sidebar item
  stays selected and the heading remains Categories. **Back to categories**,
  breadcrumb links, or a sidebar item closes or leaves the page. Calling
  `mkt_shell_open_category_page` while on the Library page still renders the
  category page there, with **Back to library**.
- **Sub-categories:** direct child folders of the open category appear at the
  top as category cards with name and book count (including descendants).
  Clicking a card opens that sub-category page; breadcrumb links return to
  parent categories. Right-clicking a sub-category card opens the same
  category card context menu (Open category, New sub-category, Rename, Delete)
  for that sub-category. Uncategorized (category id 0) shows no sub-category
  cards.
- **Books:** `mkt_shell_open_category_page` loads all visible books in the open
  category and in all of its sub-categories into `category_books`, following the
  category parent chain. Category id 0 is Uncategorized: books directly in the
  library root. Books use the current sort order in the same fixed simple list
  as the Library page. Book actions, shortcuts, and context menus reuse the
  existing T14 handlers through `find_book`.
- **Search:** every category page and sub-category page has its own shaped
  search bar (`category-search`) above the book list. It filters only the
  books of the open category and its sub-categories by matching every token
  case-insensitively against title, filename, author, publisher, year, or
  format. `category_books` holds the filtered matches, `category_page_total`
  keeps the unfiltered count for the `X of Y books` label, and the empty state
  shows **No books match your search** with a **Clear search** action. The
  buffer is debounced with the same timing as the Library search, typed text
  and Enter are handled by the shared shaped-field input hook, and it is
  independent of the Library search query. Opening another category/sub-category
  page or closing the category page resets it. `mkt_shell_set_category_search_text`
  sets or clears it directly and reruns the filter.
- **Grouping:** the category page has a "Group by" segmented control with
  three options: None (flat list/grid), Sub-category (one heading per direct
  sub-category), and Collection (one heading per collection; a book in several
  collections appears in each, and books in no collection get a "No collection"
  group). Grouping is in-memory and does not change database storage. The
  selected value is stored in `state->category_group_by` (0/1/2) and persisted
  under the `category_group_by` settings key by `mkt_shell_set_category_group_by`,
  then restored when shell state initializes. The grouping control and the
  List/Grid view toggle share one row laid out with `CUI_JUSTIFY_BETWEEN`.
- **Category counts on the Categories page:** each Grid tile and List tree
  label shows its book total (for example `MainA (11)`), from the
  same whole-library `cat_counts` table; Uncategorized shows the indexed root
  count rather than a filesystem count.
- **Tests:** `tests/test_shell.c` checks the category page book counts for a
  main category, its sub-category, and the root, sort order creation, and
  closing the page. It also checks that category counts include sub-categories,
  that searching does not change them, renders the Categories page in Grid
  and List views, checks a legacy saved `board` preference loads as Grid,
  clicks a main-category card to open its page, and
  clicks the resulting sub-category card to open that sub-category. It also
  checks the category page search: filtering by title/filename tokens,
  case-insensitive multi-token matching, no-results state, clearing, typing
  and Enter in the field, sub-category filtering, reset on navigation/close,
  and independence from the Library search. It also right-clicks main and
  sub-category cards and Categories List tree nodes (main, nested, and
  Uncategorized) to check the context menu actions: New sub-category,
  Rename, Delete (including disabled actions and root-level New Category for
  Uncategorized), and Open category navigation. Optional screenshots:
  `MKT_SHELL_CATEGORY_PAGE_SHOT`, `MKT_SHELL_CATEGORY_SEARCH_SHOT`,
  `MKT_SHELL_CATEGORY_CONTEXT_MENU_SHOT`,
  `MKT_SHELL_CATEGORY_LIST_CONTEXT_MENU_SHOT`,
  `MKT_SHELL_CATEGORIES_CATEGORY_SHOT`, `MKT_SHELL_CATEGORIES_PAGE_SHOT`, and
  `MKT_SHELL_CATEGORIES_GRID_SHOT`.

## 11. Risks and remaining notes

Risks:
- PDF/book parsing is an untrusted-input boundary; limits and per-file error
  isolation are mandatory. Fuzzing is planned in T25.
- Windows filenames are case-insensitive; Linux is case-sensitive. The
  lowercase key columns handle this.
- Long Windows paths (>260 chars) may need `\\?\` handling in `fileops.c`.
- Legacy `.doc` metadata is best-effort and may be empty for many files.
- Arabic tokenization and RTL are deferred to T13/T24 and must not be
  half-built now.
- Search performance at 8,000+ rows is a claim until measured in T13.

Decisions confirmed by the user: D1 pdfio, MITNC-1.0 license (open source
except Anthropic, PBC), D2 vendored SQLite amalgamation, D3 minimal DOC
reader behind a swappable interface, D4 nested categories up to 20 levels,
data folder confirmed, RTL/LTR-ready architecture, zlib 1.3.1 fetched by
CMake at configure time. No open decisions remain for T01.
