cmake_minimum_required(VERSION 3.14)
project(maktabati C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

include(FetchContent)
# Arabic-script shaping and bidi for the brand and, later, the Arabic UI (T24).
set(CUI_TEXT_SHAPING ON CACHE BOOL "Enable CUI Arabic-script shaped text" FORCE)
FetchContent_Declare(cui
    GIT_REPOSITORY https://github.com/yappologistic/CUI.git
    GIT_TAG v1.6.0)
FetchContent_MakeAvailable(cui)

# Metadata extraction dependencies (T09), pinned versions. See docs/architecture.md.
set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(ZLIB_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(ZLIB_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(ZLIB_BUILD_STATIC ON CACHE BOOL "" FORCE)
FetchContent_Declare(zlib
    GIT_REPOSITORY https://github.com/madler/zlib.git
    GIT_TAG v1.3.1)
FetchContent_MakeAvailable(zlib)

set(MINIZ_NO_TIME ON CACHE BOOL "" FORCE)
FetchContent_Declare(miniz
    GIT_REPOSITORY https://github.com/richgel999/miniz.git
    GIT_TAG 3.1.2)
FetchContent_MakeAvailable(miniz)

set(EXPAT_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(EXPAT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(EXPAT_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(EXPAT_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(EXPAT_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(expat
    GIT_REPOSITORY https://github.com/libexpat/libexpat.git
    GIT_TAG R_2_11_0
    SOURCE_SUBDIR expat)
FetchContent_MakeAvailable(expat)

set(PDFIO_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(PDFIO_BUILD_STATIC ON CACHE BOOL "" FORCE)
FetchContent_Declare(pdfio
    GIT_REPOSITORY https://github.com/michaelrsweet/pdfio.git
    GIT_TAG v1.6.7)
FetchContent_MakeAvailable(pdfio)
FetchContent_GetProperties(pdfio SOURCE_DIR MKT_PDFIO_SOURCE_DIR)
if(NOT MKT_PDFIO_SOURCE_DIR)
    set(MKT_PDFIO_SOURCE_DIR "${CMAKE_BINARY_DIR}/_deps/pdfio-src")
endif()

# pdfio ships an autotools makefile, not a CMake project. Build it as a static
# library from the fetched sources.
add_library(pdfio STATIC
    ${MKT_PDFIO_SOURCE_DIR}/pdfio-aes.c
    ${MKT_PDFIO_SOURCE_DIR}/pdfio-array.c
    ${MKT_PDFIO_SOURCE_DIR}/pdfio-common.c
    ${MKT_PDFIO_SOURCE_DIR}/pdfio-content.c
    ${MKT_PDFIO_SOURCE_DIR}/pdfio-crypto.c
    ${MKT_PDFIO_SOURCE_DIR}/pdfio-dict.c
    ${MKT_PDFIO_SOURCE_DIR}/pdfio-file.c
    ${MKT_PDFIO_SOURCE_DIR}/pdfio-md5.c
    ${MKT_PDFIO_SOURCE_DIR}/pdfio-object.c
    ${MKT_PDFIO_SOURCE_DIR}/pdfio-page.c
    ${MKT_PDFIO_SOURCE_DIR}/pdfio-rc4.c
    ${MKT_PDFIO_SOURCE_DIR}/pdfio-sha256.c
    ${MKT_PDFIO_SOURCE_DIR}/pdfio-stream.c
    ${MKT_PDFIO_SOURCE_DIR}/pdfio-string.c
    ${MKT_PDFIO_SOURCE_DIR}/pdfio-token.c
    ${MKT_PDFIO_SOURCE_DIR}/pdfio-value.c
    ${MKT_PDFIO_SOURCE_DIR}/ttf.c)
target_include_directories(pdfio PUBLIC ${MKT_PDFIO_SOURCE_DIR})
target_link_libraries(pdfio PUBLIC zlibstatic)
if(MSVC)
    target_compile_options(pdfio PRIVATE /W0)
    target_compile_definitions(pdfio PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(pdfio PRIVATE -w)
endif()

set(MKT_THIRD_PARTY_INCLUDE ${cui_SOURCE_DIR}/third_party)
set(MKT_METADATA_SOURCES
    ${CMAKE_SOURCE_DIR}/src/metadata/metadata.c
    ${CMAKE_SOURCE_DIR}/src/metadata/meta_util.c
    ${CMAKE_SOURCE_DIR}/src/metadata/zip_util.c
    ${CMAKE_SOURCE_DIR}/src/metadata/docx.c
    ${CMAKE_SOURCE_DIR}/src/metadata/epub.c
    ${CMAKE_SOURCE_DIR}/src/metadata/pdf.c
    ${CMAKE_SOURCE_DIR}/src/metadata/doc.c
    ${CMAKE_SOURCE_DIR}/src/metadata/image_util.c
    ${CMAKE_SOURCE_DIR}/src/metadata/cover.c
    ${CMAKE_SOURCE_DIR}/src/metadata/cover_gen.c)
set(MKT_METADATA_LIBS miniz expat::expat pdfio zlibstatic)
set(MKT_COVER_STORE_SOURCE ${CMAKE_SOURCE_DIR}/src/library/cover_store.c)

add_library(sqlite3 STATIC third_party/sqlite/sqlite3.c)
target_include_directories(sqlite3 PUBLIC third_party/sqlite)
target_compile_definitions(sqlite3 PUBLIC
    SQLITE_ENABLE_FTS5
    SQLITE_THREADSAFE=1
    SQLITE_DQS=0
    SQLITE_DEFAULT_FOREIGN_KEYS=1)
if(MSVC)
    target_compile_options(sqlite3 PRIVATE /W0)
    target_compile_definitions(sqlite3 PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(sqlite3 PRIVATE -w)
endif()

add_executable(maktabati
    main.c
    src/app/app.c
    src/app/config.c
    src/app/log.c
    src/platform/data_dir.c
    src/platform/http_download.c
    src/platform/shell_ops.c
    src/core/errors.c
    src/library/book_ops.c
    src/library/category_fs.c
    src/library/cover_store.c
    src/library/import_job.c
    src/library/importer.c
    src/library/library_root.c
    src/library/scan_job.c
    src/library/scanner.c
    src/library/watcher.c
    ${MKT_METADATA_SOURCES}
    src/search/search.c
    src/storage/db.c
    src/storage/migrate.c
    src/storage/repo_books.c
    src/storage/repo_categories.c
    src/storage/repo_search.c
    src/storage/repo_settings.c
         src/storage/repo_tags.c
     src/storage/repo_collections.c
         ${CMAKE_SOURCE_DIR}/src/storage/repo_reading.c
     ${CMAKE_SOURCE_DIR}/src/storage/repo_notes.c


    src/ui/book_card.c
    src/ui/cover_cache.c
    src/ui/font_catalog.c
    src/ui/shell.c
    src/ui/reader_palette.c
    src/ui/strings.c)
target_include_directories(maktabati PRIVATE src ${MKT_THIRD_PARTY_INCLUDE})
target_link_libraries(maktabati PRIVATE cui::cui sqlite3 ${MKT_METADATA_LIBS})
if(WIN32)
    target_link_libraries(maktabati PRIVATE shell32 winhttp)
endif()
if(MSVC)
    target_compile_options(maktabati PRIVATE /W4 /utf-8)
    target_compile_definitions(maktabati PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(maktabati PRIVATE -Wall -Wextra)
endif()
cui_app_target(maktabati)
if(WIN32)
    target_sources(maktabati PRIVATE ${CMAKE_SOURCE_DIR}/assets/logo.rc)
endif()

enable_testing()
add_subdirectory(tests)
