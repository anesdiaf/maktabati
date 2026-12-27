add_executable(test_core
    test_core.c
    ${CMAKE_SOURCE_DIR}/src/app/config.c
    ${CMAKE_SOURCE_DIR}/src/core/errors.c
    ${CMAKE_SOURCE_DIR}/src/platform/data_dir.c
    ${CMAKE_SOURCE_DIR}/src/ui/strings.c)
target_include_directories(test_core PRIVATE ${CMAKE_SOURCE_DIR}/src)
if(MSVC)
    target_compile_options(test_core PRIVATE /W4 /utf-8)
    target_compile_definitions(test_core PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(test_core PRIVATE -Wall -Wextra)
endif()
add_test(NAME test_core COMMAND test_core)

add_executable(test_storage
    test_storage.c
    ${CMAKE_SOURCE_DIR}/src/core/errors.c
    ${CMAKE_SOURCE_DIR}/src/platform/data_dir.c
    ${CMAKE_SOURCE_DIR}/src/storage/db.c
    ${CMAKE_SOURCE_DIR}/src/storage/migrate.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_books.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_search.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_settings.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_tags.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_collections.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_reading.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_notes.c
    ${CMAKE_SOURCE_DIR}/src/search/search.c)
target_include_directories(test_storage PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_storage PRIVATE sqlite3)
if(MSVC)
    target_compile_options(test_storage PRIVATE /W4 /utf-8)
    target_compile_definitions(test_storage PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(test_storage PRIVATE -Wall -Wextra)
endif()
add_test(NAME test_storage COMMAND test_storage)

set(MKT_SHELL_SOURCES
    ${CMAKE_SOURCE_DIR}/src/app/config.c
    ${CMAKE_SOURCE_DIR}/src/app/log.c
    ${CMAKE_SOURCE_DIR}/src/core/errors.c
    ${CMAKE_SOURCE_DIR}/src/library/book_ops.c
    ${CMAKE_SOURCE_DIR}/src/library/category_fs.c
    ${CMAKE_SOURCE_DIR}/src/library/cover_store.c
    ${CMAKE_SOURCE_DIR}/src/library/import_job.c
    ${CMAKE_SOURCE_DIR}/src/library/importer.c
    ${CMAKE_SOURCE_DIR}/src/library/library_root.c
    ${CMAKE_SOURCE_DIR}/src/library/scan_job.c
    ${CMAKE_SOURCE_DIR}/src/library/scanner.c
    ${CMAKE_SOURCE_DIR}/src/library/watcher.c
    ${MKT_METADATA_SOURCES}
    ${CMAKE_SOURCE_DIR}/src/platform/data_dir.c
    ${CMAKE_SOURCE_DIR}/src/platform/http_download.c
    ${CMAKE_SOURCE_DIR}/src/platform/shell_ops.c
    ${CMAKE_SOURCE_DIR}/src/storage/db.c
    ${CMAKE_SOURCE_DIR}/src/storage/migrate.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_books.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_categories.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_search.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_settings.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_tags.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_collections.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_reading.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_notes.c
    ${CMAKE_SOURCE_DIR}/src/search/search.c
    ${CMAKE_SOURCE_DIR}/src/ui/book_card.c
    ${CMAKE_SOURCE_DIR}/src/ui/cover_cache.c
    ${CMAKE_SOURCE_DIR}/src/ui/font_catalog.c
    ${CMAKE_SOURCE_DIR}/src/ui/shell.c
    ${CMAKE_SOURCE_DIR}/src/ui/reader_palette.c
    ${CMAKE_SOURCE_DIR}/src/ui/strings.c)

add_executable(test_shell test_shell.c ${MKT_SHELL_SOURCES})
target_include_directories(test_shell PRIVATE ${CMAKE_SOURCE_DIR}/src ${MKT_THIRD_PARTY_INCLUDE})
target_link_libraries(test_shell PRIVATE cui::cui sqlite3 ${MKT_METADATA_LIBS})
if(WIN32)
    target_link_libraries(test_shell PRIVATE shell32 winhttp)
endif()
if(MSVC)
    target_compile_options(test_shell PRIVATE /W4 /utf-8)
    target_compile_definitions(test_shell PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(test_shell PRIVATE -Wall -Wextra)
endif()
add_test(NAME test_shell COMMAND test_shell)

add_executable(test_library
    test_library.c
    ${CMAKE_SOURCE_DIR}/src/app/log.c
    ${CMAKE_SOURCE_DIR}/src/core/errors.c
    ${CMAKE_SOURCE_DIR}/src/library/category_fs.c
    ${CMAKE_SOURCE_DIR}/src/library/library_root.c
    ${CMAKE_SOURCE_DIR}/src/platform/data_dir.c
    ${CMAKE_SOURCE_DIR}/src/storage/db.c
    ${CMAKE_SOURCE_DIR}/src/storage/migrate.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_categories.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_settings.c)
target_include_directories(test_library PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_library PRIVATE sqlite3)
if(MSVC)
    target_compile_options(test_library PRIVATE /W4 /utf-8)
    target_compile_definitions(test_library PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(test_library PRIVATE -Wall -Wextra)
endif()
add_test(NAME test_library COMMAND test_library)

add_executable(test_import
    test_import.c
    ${CMAKE_SOURCE_DIR}/src/app/log.c
    ${CMAKE_SOURCE_DIR}/src/core/errors.c
    ${CMAKE_SOURCE_DIR}/src/library/category_fs.c
    ${CMAKE_SOURCE_DIR}/src/library/import_job.c
    ${CMAKE_SOURCE_DIR}/src/library/importer.c
    ${CMAKE_SOURCE_DIR}/src/library/library_root.c
    ${CMAKE_SOURCE_DIR}/src/platform/data_dir.c
    ${CMAKE_SOURCE_DIR}/src/storage/db.c
    ${CMAKE_SOURCE_DIR}/src/storage/migrate.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_categories.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_settings.c)
target_include_directories(test_import PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_import PRIVATE sqlite3)
if(MSVC)
    target_compile_options(test_import PRIVATE /W4 /utf-8)
    target_compile_definitions(test_import PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(test_import PRIVATE -Wall -Wextra)
endif()
add_test(NAME test_import COMMAND test_import)

add_executable(bench_scan
    bench_scan.c
    ${CMAKE_SOURCE_DIR}/src/app/log.c
    ${CMAKE_SOURCE_DIR}/src/core/errors.c
    ${CMAKE_SOURCE_DIR}/src/library/category_fs.c
    ${CMAKE_SOURCE_DIR}/src/library/cover_store.c
    ${CMAKE_SOURCE_DIR}/src/library/library_root.c
    ${CMAKE_SOURCE_DIR}/src/library/scan_job.c
    ${CMAKE_SOURCE_DIR}/src/library/scanner.c
    ${CMAKE_SOURCE_DIR}/src/library/watcher.c
    ${MKT_METADATA_SOURCES}
    ${CMAKE_SOURCE_DIR}/src/platform/data_dir.c
    ${CMAKE_SOURCE_DIR}/src/storage/db.c
    ${CMAKE_SOURCE_DIR}/src/storage/migrate.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_books.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_categories.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_settings.c)
target_include_directories(bench_scan PRIVATE ${CMAKE_SOURCE_DIR}/src ${MKT_THIRD_PARTY_INCLUDE})
target_link_libraries(bench_scan PRIVATE sqlite3 ${MKT_METADATA_LIBS})
if(MSVC)
    target_compile_options(bench_scan PRIVATE /W4 /utf-8)
    target_compile_definitions(bench_scan PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(bench_scan PRIVATE -Wall -Wextra)
endif()

add_executable(test_scan
    test_scan.c
    ${CMAKE_SOURCE_DIR}/src/app/log.c
    ${CMAKE_SOURCE_DIR}/src/core/errors.c
    ${CMAKE_SOURCE_DIR}/src/library/category_fs.c
    ${CMAKE_SOURCE_DIR}/src/library/cover_store.c
    ${CMAKE_SOURCE_DIR}/src/library/library_root.c
    ${CMAKE_SOURCE_DIR}/src/library/scan_job.c
    ${CMAKE_SOURCE_DIR}/src/library/scanner.c
    ${CMAKE_SOURCE_DIR}/src/library/watcher.c
    ${MKT_METADATA_SOURCES}
    ${CMAKE_SOURCE_DIR}/src/platform/data_dir.c
    ${CMAKE_SOURCE_DIR}/src/storage/db.c
    ${CMAKE_SOURCE_DIR}/src/storage/migrate.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_books.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_categories.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_settings.c)
target_include_directories(test_scan PRIVATE ${CMAKE_SOURCE_DIR}/src ${MKT_THIRD_PARTY_INCLUDE})
target_link_libraries(test_scan PRIVATE sqlite3 ${MKT_METADATA_LIBS})
if(MSVC)
    target_compile_options(test_scan PRIVATE /W4 /utf-8)
    target_compile_definitions(test_scan PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(test_scan PRIVATE -Wall -Wextra)
endif()
add_test(NAME test_scan COMMAND test_scan)

add_executable(test_ops
    test_ops.c
    ${CMAKE_SOURCE_DIR}/src/app/log.c
    ${CMAKE_SOURCE_DIR}/src/core/errors.c
    ${CMAKE_SOURCE_DIR}/src/library/book_ops.c
    ${CMAKE_SOURCE_DIR}/src/library/category_fs.c
    ${CMAKE_SOURCE_DIR}/src/library/cover_store.c
    ${CMAKE_SOURCE_DIR}/src/library/importer.c
    ${CMAKE_SOURCE_DIR}/src/library/library_root.c
    ${CMAKE_SOURCE_DIR}/src/library/scanner.c
    ${MKT_METADATA_SOURCES}
    ${CMAKE_SOURCE_DIR}/src/platform/data_dir.c
    ${CMAKE_SOURCE_DIR}/src/storage/db.c
    ${CMAKE_SOURCE_DIR}/src/storage/migrate.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_books.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_categories.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_settings.c)
target_include_directories(test_ops PRIVATE ${CMAKE_SOURCE_DIR}/src ${MKT_THIRD_PARTY_INCLUDE})
target_link_libraries(test_ops PRIVATE sqlite3 ${MKT_METADATA_LIBS})
if(MSVC)
    target_compile_options(test_ops PRIVATE /W4 /utf-8)
    target_compile_definitions(test_ops PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(test_ops PRIVATE -Wall -Wextra)
endif()
add_test(NAME test_ops COMMAND test_ops)

add_executable(test_metadata
    test_metadata.c
    ${CMAKE_SOURCE_DIR}/src/app/log.c
    ${CMAKE_SOURCE_DIR}/src/core/errors.c
    ${CMAKE_SOURCE_DIR}/src/library/category_fs.c
    ${CMAKE_SOURCE_DIR}/src/library/cover_store.c
    ${CMAKE_SOURCE_DIR}/src/library/library_root.c
    ${CMAKE_SOURCE_DIR}/src/library/scanner.c
    ${MKT_METADATA_SOURCES}
    ${CMAKE_SOURCE_DIR}/src/platform/data_dir.c
    ${CMAKE_SOURCE_DIR}/src/storage/db.c
    ${CMAKE_SOURCE_DIR}/src/storage/migrate.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_books.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_categories.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_settings.c)
target_include_directories(test_metadata PRIVATE ${CMAKE_SOURCE_DIR}/src ${MKT_THIRD_PARTY_INCLUDE})
target_link_libraries(test_metadata PRIVATE sqlite3 ${MKT_METADATA_LIBS})
if(MSVC)
    target_compile_options(test_metadata PRIVATE /W4 /utf-8)
    target_compile_definitions(test_metadata PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(test_metadata PRIVATE -Wall -Wextra)
endif()
add_test(NAME test_metadata COMMAND test_metadata)

add_executable(test_book_card
    test_book_card.c
    ${CMAKE_SOURCE_DIR}/src/ui/book_card.c
    ${CMAKE_SOURCE_DIR}/src/ui/strings.c)
target_include_directories(test_book_card PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_book_card PRIVATE cui::cui)
if(MSVC)
    target_compile_options(test_book_card PRIVATE /W4 /utf-8)
    target_compile_definitions(test_book_card PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(test_book_card PRIVATE -Wall -Wextra)
endif()
add_test(NAME test_book_card COMMAND test_book_card)

add_executable(test_search
    test_search.c
    ${CMAKE_SOURCE_DIR}/src/core/errors.c
    ${CMAKE_SOURCE_DIR}/src/platform/data_dir.c
    ${CMAKE_SOURCE_DIR}/src/storage/db.c
    ${CMAKE_SOURCE_DIR}/src/storage/migrate.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_books.c
    ${CMAKE_SOURCE_DIR}/src/storage/repo_search.c
    ${CMAKE_SOURCE_DIR}/src/search/search.c)
target_include_directories(test_search PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_search PRIVATE sqlite3)
if(MSVC)
    target_compile_options(test_search PRIVATE /W4 /utf-8)
    target_compile_definitions(test_search PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(test_search PRIVATE -Wall -Wextra)
endif()
add_test(NAME test_search COMMAND test_search)
