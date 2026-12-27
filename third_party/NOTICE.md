# Third-party notices

## SQLite 3.55.0 (amalgamation)

- Files: `sqlite/sqlite3.c`, `sqlite/sqlite3.h`
- Source: https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip
- License: public domain (https://www.sqlite.org/copyright.html)
- Built with: `SQLITE_ENABLE_FTS5`, `SQLITE_THREADSAFE=1`, `SQLITE_DQS=0`,
  `SQLITE_DEFAULT_FOREIGN_KEYS=1`.
- Unmodified upstream files.

## miniz 3.1.2

- Source: https://github.com/richgel999/miniz (fetched by CMake `FetchContent`,
  pinned tag `3.1.2`)
- License: MIT (see `LICENSE` in the fetched sources).
- Used for reading ZIP entries in EPUB and DOCX files.

## Expat 2.11.0

- Source: https://github.com/libexpat/libexpat (fetched by CMake `FetchContent`,
  pinned tag `R_2_11_0`)
- License: MIT (see `COPYING` in the fetched sources).
- Used for reading EPUB and DOCX XML metadata.

## pdfio 1.6.7

- Source: https://github.com/michaelrsweet/pdfio (fetched by CMake
  `FetchContent`, pinned tag `v1.6.7`)
- License: Apache-2.0 with LLVM exception (see `LICENSE` in the fetched
  sources).
- Used for reading PDF Info metadata.

## zlib 1.3.1

- Source: https://github.com/madler/zlib (fetched by CMake `FetchContent`,
  pinned tag `v1.3.1`)
- License: zlib license (see `LICENSE` in the fetched sources).
- Used by pdfio for Flate decompression.

## CUI v1.6.0

- Source: https://github.com/yappologistic/CUI (fetched by CMake `FetchContent`)
- License: MIT. CUI embeds Inter, Geist and Lucide fonts/icons; keep CUI's
  `THIRD_PARTY.md` and license files with released builds.

## Google Fonts (downloaded on demand, T38)

- Source: https://fonts.google.com
- License: SIL Open Font License 1.1 (OFL) for the offered families.
- Families are listed in `docs/FONTS.md`. Fonts are not bundled; they are downloaded
  only when the user selects them and cached under `<app data>/fonts/`.
- Google and Google Sans are trademarks of Google LLC; the upstream trademark
  notice applies.
- No font bytes are committed to this repository.
