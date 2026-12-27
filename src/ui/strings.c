#include "ui/strings.h"





static const char *const g_strings_en[MKT_S_COUNT] = {


    [MKT_S_APP_NAME] = "مكتبتي",


    [MKT_S_WINDOW_TITLE] = "مكتبتي",


    [MKT_S_WELCOME] = "Hello world",


    [MKT_S_ABOUT_TITLE] = "About",


    [MKT_S_ABOUT_MADE_BY] = "Made by Anes Diaf",


    [MKT_S_ABOUT_VERSION_FMT] = "Version %s",


    [MKT_S_NAV_SECTION_LIBRARY] = "Library",


    [MKT_S_NAV_SECTION_READING] = "Reading",


    [MKT_S_NAV_SECTION_ORGANIZE] = "Organize",


    [MKT_S_NAV_MENU] = "Menu",


    [MKT_S_NAV_LIBRARY] = "Library",


    [MKT_S_NAV_CATEGORIES] = "Categories",


    [MKT_S_NAV_COLLECTIONS] = "Collections",


    [MKT_S_NAV_READING_LIST] = "Reading List",


    [MKT_S_NAV_CURRENTLY_READING] = "Currently Reading",


    [MKT_S_NAV_TAGS] = "Tags",


    [MKT_S_NAV_AUTHORS] = "Authors",


    [MKT_S_NAV_PUBLISHERS] = "Publishers",


    [MKT_S_NAV_SETTINGS] = "Settings",


    [MKT_S_NAV_ABOUT] = "About",


    [MKT_S_SETTINGS_RESCAN] = "Rescan library",


    [MKT_S_SETTINGS_MISSING_FILES] = "Missing files",


    [MKT_S_SETTINGS_READER_PALETTE_CHANGED] = "Reader palette changed.",


    [MKT_S_SETTINGS_BACKUP_DB] = "Backup database",


    [MKT_S_SETTINGS_BACKUP_OK] = "Database backup saved.",


    [MKT_S_SETTINGS_BACKUP_FAIL] = "Could not create backup.",


    [MKT_S_SETTINGS_CLEAR_CACHE] = "Clear cover cache",


    [MKT_S_SETTINGS_CACHE_CLEARED] = "Cover cache cleared.",


    [MKT_S_SETTINGS_USE_PALETTE] = "Use this palette",


    [MKT_S_SETTINGS_SELECTED] = "Selected",


    [MKT_S_SETTINGS_APPEARANCE] = "Appearance",


    [MKT_S_SETTINGS_READER_APPEARANCE] = "Reader Appearance",


    [MKT_S_SETTINGS_DATA_STORAGE] = "Data & Storage",
    [MKT_S_SETTINGS_LANGUAGE] = "Language",
    [MKT_S_SETTINGS_THEME_LIGHT] = "Light",
    [MKT_S_SETTINGS_THEME_DARK] = "Dark",
    [MKT_S_SETTINGS_THEME_SYSTEM] = "System",
    [MKT_S_SETTINGS_FONT_EN] = "Font (English)",
    [MKT_S_SETTINGS_FONT_AR] = "Font (Arabic)",
    [MKT_S_SETTINGS_FONT_SYSTEM_DEFAULT] = "System default",
    [MKT_S_SETTINGS_FONT_DEFAULT_BTN] = "Default font",
    [MKT_S_SETTINGS_FONTS] = "Fonts",
    [MKT_S_SETTINGS_LANG_EN] = "English",
    [MKT_S_SETTINGS_LANG_AR] = "Arabic",
    [MKT_S_SETTINGS_FONT_DOWNLOAD_FAILED] = "Font download failed",
    [MKT_S_SETTINGS_FONT_DOWNLOAD_DONE] = "Font downloaded",
    [MKT_S_SETTINGS_FONT_SIZE] = "Font size",
    [MKT_S_SETTINGS_SCAN_REPORT_FMT] = "Found %zu, added %zu, updated %zu, missing %zu, errors %zu",
    [MKT_S_SETTINGS_UNKNOWN] = "Unknown",
    [MKT_S_SETTINGS_STORAGE_DESC] = "Database, covers, and settings are stored here.",
    [MKT_S_SETTINGS_BACKUP_TITLE] = "Backup database",
    [MKT_S_SETTINGS_FONT_LABEL_EN] = "English",
    [MKT_S_SETTINGS_FONT_LABEL_AR] = "Arabic",


    [MKT_S_NOTES] = "Notes",
    [MKT_S_EDIT] = "Edit",
    [MKT_S_OPEN_DOCUMENT] = "Open document",
    [MKT_S_BOOK_PAGE_CHAPTER] = "Chapter",
    [MKT_S_BOOK_PAGE_PAGE] = "Page",
    [MKT_S_BOOK_PAGE_PAGES] = "Pages",
    [MKT_S_BOOK_PAGE_PERCENT] = "Percent",
    [MKT_S_BOOK_PAGE_UPDATED_FMT] = "Updated %s",
    [MKT_S_BOOK_PAGE_PAGE_FMT] = "Page %d",
    [MKT_S_BOOK_PAGE_PAGE_OF_FMT] = "Page %d of %d",
    [MKT_S_BOOK_PAGE_CHAPTER_FMT] = "Chapter %s",
    [MKT_S_ENTITY_VIEW_BOOKS] = "View books",
    [MKT_S_SEARCH_AUTHORS] = "Search authors",
    [MKT_S_SEARCH_PUBLISHERS] = "Search publishers",
    [MKT_S_SEARCH_COUNTRIES] = "Search countries",
    [MKT_S_SEARCH_YEARS] = "Search years",
    [MKT_S_CR_STAT_READING] = "Reading",
    [MKT_S_CR_STAT_PAGES_READ] = "Pages read",
    [MKT_S_CR_STAT_AVG_PROGRESS] = "Avg. progress",
    [MKT_S_CR_SEARCH_LABEL] = "Search current reads",
    [MKT_S_CR_TAB_CURRENT] = "Currently reading",
    [MKT_S_CR_TAB_PAUSED] = "Paused",
    [MKT_S_CR_COMPLETED] = "Completed",
    [MKT_S_CR_COUNT_FMT] = "%d books",
    [MKT_S_BACK] = "Back",
    [MKT_S_NOTES_ADD] = "Add Note",
    [MKT_S_NOTES_EMPTY] = "No notes yet.",
    [MKT_S_LAST_READ_FMT] = "Last read: %s",


    [MKT_S_ABOUT_THIRD_PARTY] = "CUI and SQLite and format libraries.",
    [MKT_S_NAV_MISSING] = "Missing Files",
    [MKT_S_NAV_DUPLICATES] = "Duplicates",
    [MKT_S_DUPLICATES_NONE] = "No duplicate books found.",


    [MKT_S_NAV_COUNTRIES] = "Countries",


    [MKT_S_NAV_YEARS] = "Years",


    [MKT_S_PLACEHOLDER] = "This section will be added in a later task.",


    [MKT_S_LIBRARY_ROOT_LABEL] = "Library folder",


    [MKT_S_LIBRARY_NO_ROOT_TITLE] = "No library folder selected",


    [MKT_S_LIBRARY_NO_ROOT_TEXT] = "Choose a folder to hold your books and category folders.",


    [MKT_S_LIBRARY_CHOOSE] = "Choose Folder...",


    [MKT_S_LIBRARY_CHANGE] = "Change Folder...",


    [MKT_S_LIBRARY_INVALID_ROOT] = "This library folder is not accessible. Choose another folder.",


    [MKT_S_LIBRARY_PICKER_TITLE] = "Choose library folder",


    [MKT_S_LIBRARY_PICKER_FAILED] = "No folder was selected.",


    [MKT_S_LIBRARY_ROOT_SET] = "Library folder saved.",


    [MKT_S_CATEGORIES_NO_ROOT] = "Select a library folder on the Settings page first.",


    [MKT_S_CATEGORIES_NEW] = "New Category",


    [MKT_S_CATEGORIES_RENAME] = "Rename",


    [MKT_S_CATEGORIES_DELETE] = "Delete",


    [MKT_S_CATEGORIES_EMPTY] = "No folders yet. Create a category to make a folder in your library.",


    [MKT_S_CATEGORIES_NEW_TITLE] = "New Category",


    [MKT_S_CATEGORIES_NEW_NAME] = "Folder name",


    [MKT_S_CATEGORIES_INSIDE_FMT] = "Create inside %s",


    [MKT_S_CATEGORIES_CREATE] = "Create",


    [MKT_S_CATEGORIES_RENAME_TITLE] = "Rename Category",


    [MKT_S_CATEGORIES_RENAME_LABEL] = "New folder name",


    [MKT_S_CATEGORIES_DELETE_TITLE] = "Delete Category?",


    [MKT_S_CATEGORIES_DELETE_DESC_FMT] =


        "The empty folder \"%s\" will be deleted. Folders with files or subfolders cannot be deleted. No book files are deleted.",


    [MKT_S_CANCEL] = "Cancel",


    [MKT_S_DELETE] = "Delete",


    [MKT_S_CATEGORY_ERR_NAME] =


        "Use a valid folder name (no / \\ : * ? \" < > or |, and no leading/trailing space or trailing dot).",


    [MKT_S_CATEGORY_ERR_DEPTH] = "Categories can be at most 20 levels deep.",


    [MKT_S_CATEGORY_ERR_EXISTS] = "A folder with that name already exists.",


    [MKT_S_CATEGORY_ERR_NOT_EMPTY] =


        "This folder is not empty. Move or remove its contents first. Nothing was deleted.",


    [MKT_S_CATEGORY_ERR_PERMISSION] = "The folder cannot be changed (permission denied or in use).",


    [MKT_S_CATEGORY_ERR_GENERIC] = "The folder operation failed.",


    [MKT_S_CATEGORY_CREATED] = "Category folder created.",


    [MKT_S_CATEGORY_RENAMED] = "Category folder renamed.",


    [MKT_S_CATEGORY_DELETED] = "Category folder deleted.",


    [MKT_S_CATEGORIES_UNCATEGORIZED] = "Uncategorized",


    [MKT_S_CATEGORIES_UNCATEGORIZED_COUNT_FMT] =


        "%d book files are directly in the library folder (no category).",


    [MKT_S_CATEGORY_TREE_LABEL_FMT] = "%s (%d)",


    [MKT_S_SCAN_BUTTON] = "Scan Library",


    [MKT_S_SCAN_RESCAN] = "Scan Again",


    [MKT_S_SCAN_CANCEL] = "Cancel Scan",


    [MKT_S_SCAN_RUNNING] = "Scanning library",


    [MKT_S_SCAN_PROGRESS_FMT] = "%d book files found so far",


    [MKT_S_SCAN_CURRENT_FMT] = "Current: %s",


    [MKT_S_SCAN_DONE_FMT] =


        "Scan complete: %d books found (%d new, %d changed, %d missing, %d errors).",


    [MKT_S_SCAN_CANCELLED_FMT] = "Scan cancelled. %d book files found so far.",


    [MKT_S_SCAN_FAILED] = "The scan could not finish. Check that the library folder is accessible.",


    [MKT_S_SCAN_ERR_START] = "The scan could not start.",


    [MKT_S_SCAN_LAST_ERROR_FMT] = "Last skipped item: %s",
    [MKT_S_SCAN_VIEW_ERRORS] = "View scan errors",
    [MKT_S_SCAN_ERRORS_TITLE] = "Scan errors",


    [MKT_S_IMPORT_TITLE] = "Import Books",


    [MKT_S_IMPORT_DEST_LABEL] = "Destination",


    [MKT_S_IMPORT_DEST_ROOT] = "Library folder (no category)",


    [MKT_S_IMPORT_MODE_COPY] = "Copy files",


    [MKT_S_IMPORT_MODE_MOVE] = "Move files",


    [MKT_S_IMPORT_MODE_HINT] =


        "Copy keeps the original file. Move removes the original only after a safe copy is complete.",


    [MKT_S_IMPORT_DROP_TITLE] = "Drop book files here",


    [MKT_S_IMPORT_DROP_DESC] = "PDF, DOC, DOCX or EPUB, or click to browse",


    [MKT_S_IMPORT_DIALOG_TITLE] = "Import books",


    [MKT_S_IMPORT_DIALOG_FILTER] = "Books",


    [MKT_S_IMPORT_PROGRESS_LABEL] = "Importing files",


    [MKT_S_IMPORT_PROGRESS_FMT] = "%d of %d files done",


    [MKT_S_IMPORT_CURRENT_FMT] = "Current: %s",


    [MKT_S_IMPORT_DONE_FMT] = "Import finished: %d imported, %d failed, %d skipped.",


    [MKT_S_IMPORT_ERR_UNSUPPORTED] = "Unsupported file type. Only PDF, DOC, DOCX, and EPUB can be imported.",


    [MKT_S_IMPORT_ERR_DEST] = "The destination folder is not available.",


    [MKT_S_IMPORT_ERR_SOURCE] = "A source file could not be read or was not found.",


    [MKT_S_IMPORT_ERR_PERMISSION] = "Permission denied while importing a file.",


    [MKT_S_IMPORT_ERR_EXISTS] = "A free destination name could not be found.",


    [MKT_S_IMPORT_ERR_IO] = "A file could not be imported.",


    [MKT_S_IMPORT_LAST_ERROR_FMT] = "Last error: %s (%s)",


    [MKT_S_IMPORT_ERR_START] = "The import could not start.",


    [MKT_S_IMPORT_CONFLICT_TITLE] = "File already exists",


    [MKT_S_IMPORT_CONFLICT_DESC_FMT] = "\"%s\" already exists in %s. Choose what to do.",


    [MKT_S_IMPORT_OVERWRITE] = "Overwrite",


    [MKT_S_IMPORT_KEEP_BOTH] = "Add Number",


    [MKT_S_SETTINGS_LIBRARY_TITLE] = "Library folder",


    [MKT_S_SETTINGS_LIBRARY_DESC] =


        "Your books and category folders live in this folder. You can change it here.",


    [MKT_S_DASHBOARD_TOTAL] = "Total books",


    [MKT_S_DASHBOARD_CATEGORIES] = "Categories",


    [MKT_S_DASHBOARD_UNCATEGORIZED] = "Uncategorized",


    [MKT_S_DASHBOARD_MISSING] = "Missing files",


    [MKT_S_DASHBOARD_EMPTY] = "No books yet. Import books or scan the library folder.",


    [MKT_S_DASHBOARD_MISSING_BADGE] = "Missing",


    [MKT_S_BOOK_ACTIONS_TITLE] = "Actions",


    [MKT_S_BOOK_OPEN] = "Open",


    [MKT_S_BOOK_REVEAL] = "Show in Folder",


    [MKT_S_BOOK_DEST_LABEL] = "Destination",


    [MKT_S_BOOK_MOVE] = "Move Here",


    [MKT_S_BOOK_COPY] = "Copy",


    [MKT_S_BOOK_CUT] = "Cut",


    [MKT_S_BOOK_PASTE] = "Paste Here",


    [MKT_S_BOOK_REMOVE] = "Remove from Library",


    [MKT_S_BOOK_DELETE_FILE] = "Delete File...",


    [MKT_S_BOOK_CLOSE] = "Close",


    [MKT_S_BOOK_CLIPBOARD_TITLE] = "Clipboard",


    [MKT_S_BOOK_CLIPBOARD_COPY_FMT] = "Copied: %s",


    [MKT_S_BOOK_CLIPBOARD_CUT_FMT] = "Cut: %s",


    [MKT_S_BOOK_PASTE_HERE_FMT] = "Paste \"%s\" into %s",


    [MKT_S_BOOK_COPIED_MSG] = "Book copied. Choose a destination and use Paste Here.",


    [MKT_S_BOOK_CUT_MSG] = "Book cut. Choose a destination and use Paste Here.",


    [MKT_S_BOOK_MOVED_FMT] = "Moved \"%s\" to %s.",


    [MKT_S_BOOK_COPIED_FMT] = "Copied \"%s\" to %s.",


    [MKT_S_BOOK_REMOVE_TITLE] = "Remove from Library?",


    [MKT_S_BOOK_REMOVE_DESC_FMT] =


        "\"%s\" will be removed from the library list. The file stays on disk. You can add it again with Import or a scan.",


    [MKT_S_BOOK_REMOVE_BUTTON] = "Remove",


    [MKT_S_BOOK_REMOVED_FMT] = "Removed \"%s\" from the library. The file was not changed.",


    [MKT_S_BOOK_DELETE_TITLE] = "Delete File Permanently?",


    [MKT_S_BOOK_DELETE_DESC_FMT] =


        "The file \"%s\" will be permanently deleted from the folder. This cannot be undone.",


    [MKT_S_BOOK_DELETED_FMT] = "Deleted \"%s\" from disk.",


    [MKT_S_BOOK_BUSY] = "Wait for the current scan or import to finish first.",


    [MKT_S_BOOK_OPEN_FAILED_FMT] = "Could not open \"%s\".",


    [MKT_S_BOOK_OP_FAILED_FMT] = "The operation failed: %s",


    [MKT_S_BOOK_MOVE_FAILED_FMT] = "The file moved, but the library record could not be updated: %s",


    [MKT_S_BOOK_DELETE_FAILED_FMT] = "Could not delete the file: %s",


    [MKT_S_COVER_LABEL] = "Cover",


    [MKT_S_COVER_CHANGE] = "Change Cover...",


    [MKT_S_COVER_CHANGED_FMT] = "Cover changed for \"%s\".",


    [MKT_S_COVER_FAILED] = "The cover image could not be used. Choose a JPEG or PNG image.",


    [MKT_S_COVER_DIALOG_TITLE] = "Choose cover image",


    [MKT_S_COVER_DIALOG_FILTER] = "Images",


    [MKT_S_COVER_KIND_EXTRACTED] = "From the book",


    [MKT_S_COVER_KIND_GENERATED] = "Generated cover",


    [MKT_S_COVER_KIND_CUSTOM] = "Custom cover",


    [MKT_S_COVER_NONE] = "No cover",


    [MKT_S_BOOK_CARD_NO_AUTHOR] = "No author listed",


    [MKT_S_LIBRARY_VIEW_TITLE] = "Books",


    [MKT_S_LIBRARY_VIEW_GRID] = "Grid",


    [MKT_S_LIBRARY_VIEW_COMPACT] = "Compact",


    [MKT_S_LIBRARY_VIEW_DETAILED] = "Detailed",


    [MKT_S_LIBRARY_SORT_LABEL] = "Sort by",


    [MKT_S_LIBRARY_SORT_TITLE] = "Title",


    [MKT_S_LIBRARY_SORT_AUTHOR] = "Author",


    [MKT_S_LIBRARY_SORT_YEAR] = "Year",


    [MKT_S_LIBRARY_SORT_ADDED] = "Date Added",


    [MKT_S_LIBRARY_SORT_FILENAME] = "File Name",


    [MKT_S_LIBRARY_SORT_ASC] = "Ascending order",


    [MKT_S_LIBRARY_SORT_DESC] = "Descending order",


    [MKT_S_LIBRARY_VIEW_SAVE_FAILED] = "The view preference could not be saved.",


    [MKT_S_LIBRARY_LOADING] = "Loading your library...",


    [MKT_S_LIBRARY_EMPTY_TITLE] = "Your library is empty",


    [MKT_S_LIBRARY_EMPTY_DESC] = "Scan the library folder or import books to add them here.",


    [MKT_S_LIBRARY_ERROR_TITLE] = "Could not load your library",


    [MKT_S_LIBRARY_ERROR_DESC] = "The book list could not be read from the library database.",


    [MKT_S_LIBRARY_RETRY] = "Retry",


    [MKT_S_LIBRARY_ROW_ADDED_FMT] = "Added %s",


    [MKT_S_BOOK_DETAILS_TITLE] = "Book details",


    [MKT_S_BOOK_DETAILS_LOAD_FAILED] = "Could not load the book details.",


    [MKT_S_BOOK_DETAILS_TITLE_LABEL] = "Title",


    [MKT_S_BOOK_DETAILS_AUTHORS] = "Authors",


    [MKT_S_BOOK_DETAILS_PUBLISHER] = "Publisher",


    [MKT_S_BOOK_DETAILS_YEAR] = "Year",


    [MKT_S_BOOK_DETAILS_COUNTRY] = "Country",


    [MKT_S_BOOK_DETAILS_LANGUAGE] = "Language",


    [MKT_S_BOOK_DETAILS_IDENTIFIERS] = "Identifiers",


    [MKT_S_BOOK_DETAILS_DESCRIPTION] = "Description",


    [MKT_S_BOOK_DETAILS_FORMAT] = "Format",


    [MKT_S_BOOK_DETAILS_FILE] = "File",


    [MKT_S_BOOK_DETAILS_LOCATION] = "Location",


    [MKT_S_BOOK_DETAILS_COVER] = "Cover",


    [MKT_S_BOOK_DETAILS_STATUS] = "Status",


    [MKT_S_BOOK_DETAILS_TITLE_SOURCE] = "Title source",


    [MKT_S_BOOK_DETAILS_STATUS_MISSING] = "File is missing",


    [MKT_S_BOOK_DETAILS_STATUS_AVAILABLE] = "File is available",


    [MKT_S_BOOK_DETAILS_UNKNOWN] = "Not available",


    [MKT_S_SOURCE_DOCUMENT] = "From the book",


    [MKT_S_SOURCE_USER] = "Edited in app",


    [MKT_S_SOURCE_FILENAME] = "From the file name",


    [MKT_S_SOURCE_CLEARED] = "Cleared in app",


    [MKT_S_BOOK_DETAILS_EDIT] = "Edit Metadata...",


    [MKT_S_BOOK_DETAILS_CATEGORY] = "Category",


    [MKT_S_BOOK_DETAILS_SOURCE_NOTE] =


        "App metadata lives in this app's library database. Editing it does not change the document file.",


    [MKT_S_METADATA_EDIT_TITLE] = "Edit Metadata",


    [MKT_S_METADATA_EDIT_DESC] =


        "Changes are saved in the app only. The document file on disk is not modified.",


    [MKT_S_METADATA_FIELD_TITLE] = "Title",


    [MKT_S_METADATA_FIELD_AUTHORS] = "Authors",


    [MKT_S_METADATA_FIELD_PUBLISHER] = "Publisher",


    [MKT_S_METADATA_FIELD_YEAR] = "Year",


    [MKT_S_METADATA_FIELD_COUNTRY] = "Country",


    [MKT_S_METADATA_FIELD_LANGUAGE] = "Language",


    [MKT_S_METADATA_FIELD_IDENTIFIERS] = "Identifiers",


    [MKT_S_METADATA_FIELD_DESCRIPTION] = "Description",


    [MKT_S_METADATA_TITLE_PLACEHOLDER] = "Use the file name",


    [MKT_S_METADATA_YEAR_PLACEHOLDER] = "e.g. 1984",


    [MKT_S_METADATA_AUTHORS_HINT] =


        "Separate multiple authors with commas. Existing author names are reused.",


    [MKT_S_METADATA_PUBLISHER_HINT] = "An existing publisher with the same name is reused.",


    [MKT_S_METADATA_SAVE] = "Save Changes",


    [MKT_S_METADATA_SAVED] = "Metadata saved in the app. The document file was not changed.",


    [MKT_S_METADATA_ERR_YEAR] = "Enter a year from 1 to 9999, or leave the year empty.",


    [MKT_S_METADATA_ERR_SAVE] = "The metadata could not be saved. The document file was not changed.",


    [MKT_S_METADATA_ERR_GONE] = "This book is no longer in the library.",


    [MKT_S_METADATA_EDIT_VALUE] = "Edit value",


    [MKT_S_METADATA_SHAPED_PREVIEW] = "Preview while editing",


    [MKT_S_SEARCH_PLACEHOLDER] = "Search title, author, ISBN...",


    [MKT_S_SEARCH_LABEL] = "Search library",


    [MKT_S_SEARCH_IDLE_DESC] =


        "Type a title, author, or ISBN, or use filters to find a book.",


    [MKT_S_FILTERS_BUTTON] = "Filters",


    [MKT_S_FILTERS_BUTTON_COUNT_FMT] = "Filters (%d)",


    [MKT_S_FILTERS_TITLE] = "Filter books",


    [MKT_S_FILTERS_HINT] = "Combine any filters. Results update as you choose.",


[MKT_S_FILTERS_DONE] = "Done",


    [MKT_S_FILTER_CATEGORY] = "Category",


    [MKT_S_FILTER_AUTHOR] = "Author",


    [MKT_S_FILTER_PUBLISHER] = "Publisher",


    [MKT_S_FILTER_TAG] = "Tag",


    [MKT_S_FILTER_COLLECTION] = "Collection",


    [MKT_S_FILTER_FORMAT] = "Format",


    [MKT_S_FILTER_YEAR] = "Year",


    [MKT_S_FILTER_COUNTRY] = "Country",


    [MKT_S_FILTER_STATUS] = "Reading status",


    [MKT_S_FILTER_PROGRESS] = "Progress",


    [MKT_S_FILTER_ANY] = "Any",


    [MKT_S_FILTER_CLEAR_ALL] = "Clear all",


    [MKT_S_FILTER_REMOVE_FMT] = "Remove filter: %s",


    [MKT_S_FILTER_CHIP_FMT] = "%s: %s",


    [MKT_S_SEARCH_CHIP_FMT] = "Search: %s",


    [MKT_S_SEARCH_NO_RESULTS_TITLE] = "No books match your search",


    [MKT_S_SEARCH_NO_RESULTS_DESC] = "Try a different search or clear some filters.",


    [MKT_S_SEARCH_RESULTS_FMT] = "%d of %d books",


    [MKT_S_SEARCH_SORT_RELEVANCE] = "Relevance",


    [MKT_S_SEARCH_FAILED] = "The search could not be completed.",


    [MKT_S_STATUS_UNSET] = "No status",


    [MKT_S_STATUS_MUST_READ] = "Must Read",


    [MKT_S_STATUS_WANT_TO_READ] = "Want to Read",


    [MKT_S_STATUS_CURRENTLY_READING] = "Currently Reading",


    [MKT_S_STATUS_PAUSED] = "Paused",


    [MKT_S_STATUS_COMPLETED] = "Completed",


    [MKT_S_STATUS_DROPPED] = "Dropped",


    [MKT_S_PROGRESS_NOT_STARTED] = "Not started",


    [MKT_S_PROGRESS_IN_PROGRESS] = "In progress",


    [MKT_S_PROGRESS_COMPLETE] = "Completed",


    [MKT_S_BOOK_MOVE_TO] = "Move to...",


    [MKT_S_BOOK_MOVE_TITLE] = "Move Book",


    [MKT_S_BOOK_MOVE_DESC_FMT] = "Choose the folder for \"%s\".",


    [MKT_S_BOOK_ACTIONS_MENU] = "Book actions",


    [MKT_S_SHORTCUT_OPEN] = "Enter",


    [MKT_S_SHORTCUT_EDIT] = "F2",


    [MKT_S_SHORTCUT_COPY] = "Ctrl C",


    [MKT_S_SHORTCUT_CUT] = "Ctrl X",


    [MKT_S_SHORTCUT_PASTE] = "Ctrl V",


    [MKT_S_SHORTCUT_MOVE] = "Ctrl M",


    [MKT_S_SHORTCUT_REMOVE] = "Delete",


    [MKT_S_SHORTCUT_DELETE_FILE] = "Shift Delete",


    [MKT_S_CATEGORY_OPEN] = "Open category",


    [MKT_S_CATEGORY_NEW_SUBCATEGORY] = "New sub-category",


    [MKT_S_CATEGORY_BACK] = "Back to library",


    [MKT_S_CATEGORY_BACK_CATEGORIES] = "Back to categories",


    [MKT_S_CATEGORY_SUBCATEGORIES] = "Sub-categories",


    [MKT_S_CATEGORY_EMPTY] = "No books in this category.",


    [MKT_S_CATEGORY_COUNT_FMT] = "%d books",


    [MKT_S_CATEGORY_SEARCH_LABEL] = "Search in this category",


    [MKT_S_CATEGORY_SEARCH_PLACEHOLDER] = "Search title, author, filename...",


    [MKT_S_CATEGORY_SEARCH_CLEAR] = "Clear search",


    [MKT_S_CATEGORY_SEARCH_NO_RESULTS_DESC] = "Try a different search or clear the search.",


    [MKT_S_CATEGORIES_VIEW_GRID] = "Grid",


    [MKT_S_CATEGORIES_VIEW_LIST] = "List",


    [MKT_S_TAGS_NEW] = "New Tag",


    [MKT_S_TAGS_NEW_TITLE] = "New Tag",


    [MKT_S_TAGS_NAME] = "Tag name",


    [MKT_S_TAGS_CREATE] = "Create",


    [MKT_S_TAGS_RENAME_TITLE] = "Rename Tag",


    [MKT_S_TAGS_DELETE_TITLE] = "Delete Tag?",


    [MKT_S_TAGS_DELETE_DESC_FMT] = "The tag \"%s\" will be removed. Books are not changed.",


    [MKT_S_TAGS_EMPTY] = "No tags yet. Create a tag to organize books.",


    [MKT_S_TAGS_COUNT_FMT] = "%d books",


    [MKT_S_TAGS_BACK] = "Back to tags",


    [MKT_S_TAGS_ASSIGN] = "Add Tag",


    [MKT_S_TAGS_REMOVE] = "Remove",


    [MKT_S_TAGS_ADDED_FMT] = "Tagged \"%s\".",


    [MKT_S_TAGS_REMOVED_FMT] = "Tag removed.",


    /* T16: collections */


    [MKT_S_COLLECTIONS_NEW] = "New Collection",


    [MKT_S_COLLECTIONS_NEW_TITLE] = "New Collection",


    [MKT_S_COLLECTIONS_NAME] = "Collection name",


    [MKT_S_COLLECTIONS_DESC] = "Description",


    [MKT_S_COLLECTIONS_CREATE] = "Create",


    [MKT_S_COLLECTIONS_RENAME_TITLE] = "Rename Collection",


    [MKT_S_COLLECTIONS_DELETE_TITLE] = "Delete Collection?",


    [MKT_S_COLLECTIONS_DELETE_DESC_FMT] = "The collection \"%s\" will be removed. Books are not changed.",


    [MKT_S_COLLECTIONS_EMPTY] = "No collections yet. Create a collection to group books.",


    [MKT_S_COLLECTIONS_COUNT_FMT] = "%d books",


    [MKT_S_COLLECTIONS_BACK] = "Back to collections",


    [MKT_S_COLLECTIONS_ASSIGN] = "Add to Collection",


    [MKT_S_COLLECTIONS_REMOVE] = "Remove",


    /* T17: reading lists */


    [MKT_S_READING_LISTS_NEW] = "New Reading List",


    [MKT_S_READING_LISTS_NEW_TITLE] = "New Reading List",


    [MKT_S_READING_LISTS_NAME] = "List name",


    [MKT_S_READING_LISTS_CREATE] = "Create",


    [MKT_S_READING_LISTS_RENAME_TITLE] = "Rename Reading List",


    [MKT_S_READING_LISTS_DELETE_TITLE] = "Delete Reading List?",


    [MKT_S_READING_LISTS_DELETE_DESC_FMT] = "The reading list \"%s\" will be removed. Books are not changed.",


    [MKT_S_READING_LISTS_EMPTY] = "No reading lists yet. Create a reading list to plan your reading.",


    [MKT_S_READING_LISTS_COUNT_FMT] = "%d books",


    [MKT_S_READING_LISTS_BACK] = "Back to reading lists",


    [MKT_S_READING_LISTS_ASSIGN] = "Add to Reading List",


    [MKT_S_READING_LISTS_REMOVE] = "Remove",


    [MKT_S_PROGRESS_TITLE] = "Reading progress",


    [MKT_S_PROGRESS_KIND] = "Position type",


    [MKT_S_PROGRESS_PAGE] = "Page",


    [MKT_S_PROGRESS_TOTAL_PAGES] = "Total pages",


    [MKT_S_PROGRESS_PERCENT] = "Percent",


    [MKT_S_PROGRESS_CHAPTER] = "Chapter",


    [MKT_S_PROGRESS_SAVE] = "Save progress",


    [MKT_S_PROGRESS_MARK_COMPLETE] = "Mark complete",


    [MKT_S_PROGRESS_NONE] = "No progress recorded",
    [MKT_S_PROGRESS_DETAIL_PAGE_FMT] = "%.0f%%  ·  %d of %d pages  ·  %d remaining",
    [MKT_S_PROGRESS_DETAIL_PERCENT_FMT] = "%d of %d pages read  ·  %d remaining"


};





static mkt_language g_strings_lang = MKT_LANG_EN;





static const char *const g_strings_ar[MKT_S_COUNT] = {


    [MKT_S_APP_NAME] = "مكتبتي",


    [MKT_S_WINDOW_TITLE] = "مكتبتي",


    [MKT_S_NAV_LIBRARY] = "المكتبة",


    [MKT_S_NAV_CATEGORIES] = "الفئات",


    [MKT_S_NAV_COLLECTIONS] = "المجموعات",


    [MKT_S_NAV_READING_LIST] = "قائمة القراءة",


    [MKT_S_NAV_CURRENTLY_READING] = "أقرأ حالياً",


    [MKT_S_NAV_TAGS] = "الوسوم",


    [MKT_S_NAV_AUTHORS] = "المؤلفون",


    [MKT_S_NAV_PUBLISHERS] = "الناشرون",


    [MKT_S_NAV_SETTINGS] = "الإعدادات",


    [MKT_S_NAV_ABOUT] = "حول",

    [MKT_S_NAV_MISSING] = "ملفات مفقودة",
    [MKT_S_NAV_DUPLICATES] = "نسخ مكررة",
    [MKT_S_DUPLICATES_NONE] = "لا توجد كتب مكررة.",
    [MKT_S_NAV_MISSING] = "ملفات مفقودة",


    [MKT_S_NAV_COUNTRIES] = "الدول",


    [MKT_S_NAV_YEARS] = "السنوات",


    [MKT_S_SETTINGS_APPEARANCE] = "المظهر",


    [MKT_S_SETTINGS_READER_APPEARANCE] = "مظهر القارئ",


    [MKT_S_SETTINGS_DATA_STORAGE] = "البيانات والتخزين",


    [MKT_S_SETTINGS_RESCAN] = "إعادة فحص المكتبة",


    [MKT_S_SETTINGS_MISSING_FILES] = "ملفات مفقودة",


    [MKT_S_SETTINGS_BACKUP_DB] = "نسخ احتياطي لقاعدة البيانات",


    [MKT_S_SETTINGS_CLEAR_CACHE] = "مسح ذاكرة التخزين المؤقت",


    [MKT_S_NOTES] = "ملاحظات",
    [MKT_S_EDIT] = "تعديل",
    [MKT_S_OPEN_DOCUMENT] = "فتح المستند",
    [MKT_S_BOOK_PAGE_CHAPTER] = "فصل",
    [MKT_S_BOOK_PAGE_PAGE] = "صفحة",
    [MKT_S_BOOK_PAGE_PAGES] = "صفحات",
    [MKT_S_BOOK_PAGE_PERCENT] = "نسبة",
    [MKT_S_BOOK_PAGE_UPDATED_FMT] = "تم التحديث %s",
    [MKT_S_BOOK_PAGE_PAGE_FMT] = "صفحة %d",
    [MKT_S_BOOK_PAGE_PAGE_OF_FMT] = "صفحة %d من %d",
    [MKT_S_BOOK_PAGE_CHAPTER_FMT] = "فصل %s",
    [MKT_S_ENTITY_VIEW_BOOKS] = "عرض الكتب",
    [MKT_S_SEARCH_AUTHORS] = "بحث المؤلفين",
    [MKT_S_SEARCH_PUBLISHERS] = "بحث الناشرين",
    [MKT_S_SEARCH_COUNTRIES] = "بحث الدول",
    [MKT_S_SEARCH_YEARS] = "بحث السنوات",
    [MKT_S_CR_STAT_READING] = "قراءة",
    [MKT_S_CR_STAT_PAGES_READ] = "صفحات مقروءة",
    [MKT_S_CR_STAT_AVG_PROGRESS] = "متوسط التقدم",
    [MKT_S_CR_SEARCH_LABEL] = "بحث في القراءات الحالية",
    [MKT_S_CR_TAB_CURRENT] = "أقرأ حالياً",
    [MKT_S_CR_TAB_PAUSED] = "متوقف",
    [MKT_S_CR_COMPLETED] = "مكتمل",
    [MKT_S_CR_COUNT_FMT] = "%d كتاب",
    [MKT_S_BACK] = "رجوع",
    [MKT_S_NOTES_ADD] = "إضافة ملاحظة",
    [MKT_S_NOTES_EMPTY] = "لا توجد ملاحظات بعد.",
    [MKT_S_LAST_READ_FMT] = "آخر قراءة: %s",


    [MKT_S_ABOUT_MADE_BY] = "صنع بواسطة أنس ضياف",


    [MKT_S_ABOUT_THIRD_PARTY] = "CUI and SQLite and format libraries.",
    [MKT_S_WELCOME] = "مرحباً بالعالم",
    [MKT_S_NAV_SECTION_LIBRARY] = "المكتبة",
    [MKT_S_NAV_SECTION_READING] = "القراءة",
    [MKT_S_NAV_SECTION_ORGANIZE] = "التنظيم",
    [MKT_S_NAV_MENU] = "القائمة",
    [MKT_S_NAV_LIBRARY] = "المكتبة",
    [MKT_S_NAV_CATEGORIES] = "الفئات",
    [MKT_S_NAV_COLLECTIONS] = "المجموعات",
    [MKT_S_NAV_READING_LIST] = "قائمة القراءة",
    [MKT_S_NAV_CURRENTLY_READING] = "أقرأ حالياً",
    [MKT_S_NAV_TAGS] = "الوسوم",
    [MKT_S_NAV_AUTHORS] = "المؤلفون",
    [MKT_S_NAV_PUBLISHERS] = "الناشرون",
    [MKT_S_NAV_SETTINGS] = "الإعدادات",
    [MKT_S_NAV_ABOUT] = "حول",
    [MKT_S_SETTINGS_RESCAN] = "إعادة فحص المكتبة",
    [MKT_S_SETTINGS_MISSING_FILES] = "ملفات مفقودة",
    [MKT_S_SETTINGS_READER_PALETTE_CHANGED] = "تم تغيير لوحة القارئ.",
    [MKT_S_SETTINGS_BACKUP_DB] = "نسخ احتياطي لقاعدة البيانات",
    [MKT_S_SETTINGS_BACKUP_OK] = "تم حفظ النسخة الاحتياطية.",
    [MKT_S_SETTINGS_BACKUP_FAIL] = "تعذر إنشاء النسخة الاحتياطية.",
    [MKT_S_SETTINGS_CLEAR_CACHE] = "مسح ذاكرة التخزين المؤقت",
    [MKT_S_SETTINGS_CACHE_CLEARED] = "تم مسح ذاكرة التخزين المؤقت.",
    [MKT_S_SETTINGS_USE_PALETTE] = "استخدام هذه اللوحة",
    [MKT_S_SETTINGS_SELECTED] = "محدد",
    [MKT_S_SETTINGS_APPEARANCE] = "المظهر",
    [MKT_S_SETTINGS_READER_APPEARANCE] = "مظهر القارئ",
    [MKT_S_SETTINGS_DATA_STORAGE] = "البيانات والتخزين",
    [MKT_S_SETTINGS_LANGUAGE] = "اللغة",
    [MKT_S_SETTINGS_THEME_LIGHT] = "فاتح",
    [MKT_S_SETTINGS_THEME_DARK] = "داكن",
    [MKT_S_SETTINGS_THEME_SYSTEM] = "النظام",
    [MKT_S_SETTINGS_FONT_EN] = "الخط (الإنجليزية)",
    [MKT_S_SETTINGS_FONT_AR] = "الخط (العربية)",
    [MKT_S_SETTINGS_FONT_SYSTEM_DEFAULT] = "النظام الافتراضي",
    [MKT_S_SETTINGS_FONT_DEFAULT_BTN] = "الخط الافتراضي",
    [MKT_S_SETTINGS_FONTS] = "الخطوط",
    [MKT_S_SETTINGS_LANG_EN] = "الإنجليزية",
    [MKT_S_SETTINGS_LANG_AR] = "العربية",
    [MKT_S_SETTINGS_FONT_DOWNLOAD_FAILED] = "فشل تنزيل الخط",
    [MKT_S_SETTINGS_FONT_DOWNLOAD_DONE] = "تم تنزيل الخط",
    [MKT_S_SETTINGS_FONT_SIZE] = "حجم الخط",
    [MKT_S_SETTINGS_SCAN_REPORT_FMT] = "تم العثور على %zu، أُضيف %zu، حُدّث %zu، مفقود %zu، أخطاء %zu",
    [MKT_S_SETTINGS_UNKNOWN] = "غير معروف",
    [MKT_S_SETTINGS_STORAGE_DESC] = "قاعدة البيانات والصور والإعدادات مخزنة هنا.",
    [MKT_S_SETTINGS_BACKUP_TITLE] = "نسخ احتياطي لقاعدة البيانات",
    [MKT_S_SETTINGS_FONT_LABEL_EN] = "الإنجليزية",
    [MKT_S_SETTINGS_FONT_LABEL_AR] = "العربية",
    [MKT_S_NOTES] = "ملاحظات",
    [MKT_S_NAV_MISSING] = "ملفات مفقودة",
    [MKT_S_NAV_COUNTRIES] = "الدول",
    [MKT_S_NAV_YEARS] = "السنوات",
    [MKT_S_PLACEHOLDER] = "سيتم إضافة هذا القسم في مهمة لاحقة.",
    [MKT_S_LIBRARY_ROOT_LABEL] = "مجلد المكتبة",
    [MKT_S_LIBRARY_NO_ROOT_TITLE] = "لم يتم اختيار مجلد للمكتبة",
    [MKT_S_LIBRARY_NO_ROOT_TEXT] = "اختر مجلداً لحفظ كتبك ومجلدات الفئات.",
    [MKT_S_LIBRARY_CHOOSE] = "اختيار مجلد...",
    [MKT_S_LIBRARY_CHANGE] = "تغيير المجلد...",
    [MKT_S_LIBRARY_INVALID_ROOT] = "مجلد المكتبة هذا غير قابل للوصول. اختر مجلداً آخر.",
    [MKT_S_LIBRARY_PICKER_TITLE] = "اختيار مجلد المكتبة",
    [MKT_S_LIBRARY_PICKER_FAILED] = "لم يتم اختيار أي مجلد.",
    [MKT_S_LIBRARY_ROOT_SET] = "تم حفظ مجلد المكتبة.",
    [MKT_S_CATEGORIES_NO_ROOT] = "اختر مجلد مكتبة أولاً من صفحة الإعدادات.",
    [MKT_S_CATEGORIES_NEW] = "فئة جديدة",
    [MKT_S_CATEGORIES_RENAME] = "إعادة تسمية",
    [MKT_S_CATEGORIES_DELETE] = "حذف",
    [MKT_S_CATEGORIES_EMPTY] = "لا توجد مجلدات بعد. أنشئ فئة لإنشاء مجلد في مكتبتك.",
    [MKT_S_CATEGORIES_NEW_TITLE] = "فئة جديدة",
    [MKT_S_CATEGORIES_NEW_NAME] = "اسم المجلد",
    [MKT_S_CATEGORIES_INSIDE_FMT] = "إنشاء داخل %s",
    [MKT_S_CATEGORIES_CREATE] = "إنشاء",
    [MKT_S_CATEGORIES_RENAME_TITLE] = "إعادة تسمية الفئة",
    [MKT_S_CATEGORIES_RENAME_LABEL] = "اسم مجلد جديد",
    [MKT_S_CATEGORIES_DELETE_TITLE] = "حذف الفئة؟",
    [MKT_S_ABOUT_TITLE] = "حول",
    [MKT_S_ABOUT_MADE_BY] = "صنع بواسطة أنس ضياف",
    [MKT_S_ABOUT_VERSION_FMT] = "الإصدار %s",
    [MKT_S_BOOK_DETAILS_SOURCE_NOTE] = "مصدر",
    [MKT_S_METADATA_EDIT_TITLE] = "تعديل البيانات",
    [MKT_S_METADATA_EDIT_DESC] = "تعديل بيانات الكتاب.",
    [MKT_S_METADATA_FIELD_TITLE] = "العنوان",
    [MKT_S_METADATA_FIELD_AUTHORS] = "المؤلفون",
    [MKT_S_METADATA_FIELD_PUBLISHER] = "الناشر",
    [MKT_S_METADATA_FIELD_YEAR] = "السنة",
    [MKT_S_METADATA_FIELD_COUNTRY] = "الدولة",
    [MKT_S_METADATA_FIELD_LANGUAGE] = "اللغة",
    [MKT_S_METADATA_FIELD_IDENTIFIERS] = "المعرفات",
    [MKT_S_METADATA_FIELD_DESCRIPTION] = "الوصف",
    [MKT_S_METADATA_TITLE_PLACEHOLDER] = "أدخل العنوان",
    [MKT_S_METADATA_YEAR_PLACEHOLDER] = "أدخل السنة",
    [MKT_S_METADATA_AUTHORS_HINT] = "المؤلفون",
    [MKT_S_METADATA_PUBLISHER_HINT] = "الناشر",
    [MKT_S_METADATA_SAVE] = "حفظ",
    [MKT_S_METADATA_SAVED] = "تم حفظ البيانات.",
    [MKT_S_METADATA_ERR_YEAR] = "سنة غير صالحة.",
    [MKT_S_METADATA_ERR_SAVE] = "تعذر حفظ البيانات.",
    [MKT_S_METADATA_ERR_GONE] = "الكتاب غير موجود.",
    [MKT_S_METADATA_EDIT_VALUE] = "قيمة",
    [MKT_S_METADATA_SHAPED_PREVIEW] = "معاينة",
    [MKT_S_SEARCH_PLACEHOLDER] = "بحث",
    [MKT_S_SEARCH_LABEL] = "بحث",
    [MKT_S_SEARCH_IDLE_DESC] = "ابحث عن كتب.",
    [MKT_S_FILTERS_BUTTON] = "الفلاتر",
    [MKT_S_FILTERS_BUTTON_COUNT_FMT] = "الفلاتر (%d)",
    [MKT_S_FILTERS_TITLE] = "الفلاتر",
    [MKT_S_FILTERS_HINT] = "اختر الفلاتر.",
    [MKT_S_FILTERS_DONE] = "تم",
    [MKT_S_FILTER_CATEGORY] = "الفئة",
    [MKT_S_FILTER_AUTHOR] = "المؤلف",
    [MKT_S_FILTER_PUBLISHER] = "الناشر",
    [MKT_S_FILTER_TAG] = "الوسم",
    [MKT_S_FILTER_COLLECTION] = "المجموعة",
    [MKT_S_FILTER_FORMAT] = "التنسيق",
    [MKT_S_FILTER_YEAR] = "السنة",
    [MKT_S_FILTER_COUNTRY] = "الدولة",
    [MKT_S_FILTER_STATUS] = "الحالة",
    [MKT_S_FILTER_PROGRESS] = "التقدم",
    [MKT_S_FILTER_ANY] = "أي",
    [MKT_S_FILTER_CLEAR_ALL] = "مسح الكل",
    [MKT_S_FILTER_REMOVE_FMT] = "إزالة %s",
    [MKT_S_FILTER_CHIP_FMT] = "%s: %s",
    [MKT_S_SEARCH_CHIP_FMT] = "بحث: %s",
    [MKT_S_SEARCH_NO_RESULTS_TITLE] = "لا توجد نتائج",
    [MKT_S_SEARCH_NO_RESULTS_DESC] = "جرّب كلمات أخرى.",
    [MKT_S_SEARCH_RESULTS_FMT] = "%d نتيجة",
    [MKT_S_SEARCH_SORT_RELEVANCE] = "الأكثر صلة",
    [MKT_S_SEARCH_FAILED] = "فشل البحث.",
    [MKT_S_STATUS_UNSET] = "غير محدد",
    [MKT_S_STATUS_MUST_READ] = "يجب قراءته",
    [MKT_S_STATUS_WANT_TO_READ] = "أريد قراءته",
    [MKT_S_STATUS_CURRENTLY_READING] = "أقرأ حالياً",
    [MKT_S_STATUS_PAUSED] = "متوقف",
    [MKT_S_STATUS_COMPLETED] = "مكتمل",
    [MKT_S_STATUS_DROPPED] = "متروك",
    [MKT_S_PROGRESS_NOT_STARTED] = "لم يبدأ",
    [MKT_S_PROGRESS_IN_PROGRESS] = "جاري",
    [MKT_S_PROGRESS_COMPLETE] = "مكتمل",
    [MKT_S_BOOK_MOVE_TO] = "نقل إلى",
    [MKT_S_BOOK_MOVE_TITLE] = "نقل كتاب",
    [MKT_S_BOOK_MOVE_DESC_FMT] = "نقل \"%s\".",
    [MKT_S_BOOK_ACTIONS_MENU] = "الإجراءات",
    [MKT_S_SHORTCUT_OPEN] = "فتح",
    [MKT_S_SHORTCUT_EDIT] = "تعديل",
    [MKT_S_SHORTCUT_COPY] = "نسخ",
    [MKT_S_SHORTCUT_CUT] = "قص",
    [MKT_S_SHORTCUT_PASTE] = "لصق",
    [MKT_S_SHORTCUT_MOVE] = "نقل",
    [MKT_S_SHORTCUT_REMOVE] = "إزالة",
    [MKT_S_SHORTCUT_DELETE_FILE] = "حذف الملف",
    [MKT_S_CATEGORY_OPEN] = "فتح",
    [MKT_S_CATEGORY_NEW_SUBCATEGORY] = "فئة فرعية جديدة",
    [MKT_S_CATEGORY_BACK] = "رجوع",
    [MKT_S_CATEGORY_BACK_CATEGORIES] = "العودة إلى الفئات",
    [MKT_S_CATEGORY_SUBCATEGORIES] = "الفئات الفرعية",
    [MKT_S_CATEGORY_EMPTY] = "لا توجد كتب",
    [MKT_S_CATEGORY_COUNT_FMT] = "%d كتاب",
    [MKT_S_CATEGORY_SEARCH_LABEL] = "بحث",
    [MKT_S_CATEGORY_SEARCH_PLACEHOLDER] = "بحث",
    [MKT_S_CATEGORY_SEARCH_CLEAR] = "مسح",
    [MKT_S_CATEGORY_SEARCH_NO_RESULTS_DESC] = "لا توجد نتائج.",
    [MKT_S_CATEGORIES_VIEW_GRID] = "شبكة",
    [MKT_S_CATEGORIES_VIEW_LIST] = "قائمة",
    [MKT_S_TAGS_NEW] = "وسم جديد",
    [MKT_S_TAGS_NEW_TITLE] = "وسم جديد",
    [MKT_S_TAGS_NAME] = "اسم الوسم",
    [MKT_S_TAGS_CREATE] = "إنشاء",
    [MKT_S_TAGS_RENAME_TITLE] = "إعادة تسمية الوسم",
    [MKT_S_TAGS_DELETE_TITLE] = "حذف الوسم؟",
    [MKT_S_TAGS_DELETE_DESC_FMT] = "حذف الوسم \"%s\"؟",
    [MKT_S_TAGS_EMPTY] = "لا توجد وسوم.",
    [MKT_S_TAGS_COUNT_FMT] = "%d كتاب",
    [MKT_S_TAGS_BACK] = "رجوع",
    [MKT_S_TAGS_ASSIGN] = "إضافة وسم",
    [MKT_S_TAGS_REMOVE] = "إزالة وسم",
    [MKT_S_TAGS_ADDED_FMT] = "تمت إضافة الوسم.",
    [MKT_S_TAGS_REMOVED_FMT] = "تمت إزالة الوسم.",
    [MKT_S_COLLECTIONS_NEW] = "مجموعة جديدة",
    [MKT_S_COLLECTIONS_NEW_TITLE] = "مجموعة جديدة",
    [MKT_S_COLLECTIONS_NAME] = "اسم المجموعة",
    [MKT_S_COLLECTIONS_DESC] = "وصف",
    [MKT_S_COLLECTIONS_CREATE] = "إنشاء",
    [MKT_S_COLLECTIONS_RENAME_TITLE] = "إعادة تسمية المجموعة",
    [MKT_S_COLLECTIONS_DELETE_TITLE] = "حذف المجموعة؟",
    [MKT_S_COLLECTIONS_DELETE_DESC_FMT] = "حذف المجموعة \"%s\"؟",
    [MKT_S_COLLECTIONS_EMPTY] = "لا توجد مجموعات.",
    [MKT_S_COLLECTIONS_COUNT_FMT] = "%d كتاب",
    [MKT_S_COLLECTIONS_BACK] = "رجوع",
    [MKT_S_COLLECTIONS_ASSIGN] = "إضافة إلى مجموعة",
    [MKT_S_COLLECTIONS_REMOVE] = "إزالة من مجموعة",
    [MKT_S_READING_LISTS_NEW] = "قائمة قراءة جديدة",
    [MKT_S_READING_LISTS_NEW_TITLE] = "قائمة قراءة جديدة",
    [MKT_S_READING_LISTS_NAME] = "اسم القائمة",
    [MKT_S_READING_LISTS_CREATE] = "إنشاء",
    [MKT_S_READING_LISTS_RENAME_TITLE] = "إعادة تسمية القائمة",
    [MKT_S_READING_LISTS_DELETE_TITLE] = "حذف القائمة؟",
    [MKT_S_READING_LISTS_DELETE_DESC_FMT] = "حذف القائمة \"%s\"؟",
    [MKT_S_READING_LISTS_EMPTY] = "لا توجد قوائم قراءة.",
    [MKT_S_READING_LISTS_COUNT_FMT] = "%d كتاب",
    [MKT_S_READING_LISTS_BACK] = "رجوع",
    [MKT_S_READING_LISTS_ASSIGN] = "إضافة إلى قائمة",
    [MKT_S_READING_LISTS_REMOVE] = "إزالة من قائمة",
    [MKT_S_PROGRESS_TITLE] = "التقدم",
    [MKT_S_PROGRESS_KIND] = "النوع",
    [MKT_S_PROGRESS_PAGE] = "صفحة",
    [MKT_S_PROGRESS_TOTAL_PAGES] = "إجمالي الصفحات",
    [MKT_S_PROGRESS_PERCENT] = "النسبة",
    [MKT_S_PROGRESS_CHAPTER] = "الفصل",
    [MKT_S_PROGRESS_SAVE] = "حفظ التقدم",
    [MKT_S_PROGRESS_MARK_COMPLETE] = "تحديد كمكتمل",
    [MKT_S_PROGRESS_NONE] = "لا يوجد تقدم مسجل",
    [MKT_S_PROGRESS_DETAIL_PAGE_FMT] = "%.0f%%  ·  %d من %d صفحات  ·  %d متبقية",
    [MKT_S_PROGRESS_DETAIL_PERCENT_FMT] = "%d من %d صفحات تمت قراءتها  ·  %d متبقية",
    [MKT_S_CATEGORIES_DELETE_DESC_FMT] = "سيتم حذف مجلد الفئة \"%s\". يجب أن يكون المجلد فارغاً.",
    [MKT_S_CATEGORY_ERR_NAME] = "اسم غير صالح.",
    [MKT_S_CATEGORY_ERR_NOT_EMPTY] = "المجلد ليس فارغاً.",
    [MKT_S_CATEGORIES_UNCATEGORIZED_COUNT_FMT] = "غير مصنف (%d)",
    [MKT_S_CATEGORY_TREE_LABEL_FMT] = "%s (%d)",
    [MKT_S_SCAN_DONE_FMT] = "اكتمل الفحص: %d كتب.",
    [MKT_S_IMPORT_MODE_HINT] = "اختر طريقة الإضافة.",
    [MKT_S_IMPORT_CONFLICT_DESC_FMT] = "\"%s\" موجود بالفعل في %s. اختر ماذا تفعل.",
    [MKT_S_SETTINGS_LIBRARY_DESC] = "اختر مجلد المكتبة.",
    [MKT_S_BOOK_CLIPBOARD_TITLE] = "الحافظة",
    [MKT_S_BOOK_REMOVE_DESC_FMT] = "إزالة \"%s\" من المكتبة؟",
    [MKT_S_BOOK_DELETE_DESC_FMT] = "حذف \"%s\" من القرص؟",
    [MKT_S_BOOK_MOVE_FAILED_FMT] = "فشل النقل: %s",
    [MKT_S_BOOK_DELETE_FAILED_FMT] = "فشل الحذف: %s",
    [MKT_S_COVER_LABEL] = "الغلاف",
    [MKT_S_COVER_CHANGE] = "تغيير الغلاف",
    [MKT_S_COVER_CHANGED_FMT] = "تم تغيير الغلاف.",
    [MKT_S_COVER_FAILED] = "تعذر تحميل الغلاف.",
    [MKT_S_COVER_DIALOG_TITLE] = "اختيار غلاف",
    [MKT_S_COVER_DIALOG_FILTER] = "الصور",
    [MKT_S_COVER_KIND_EXTRACTED] = "مستخرج",
    [MKT_S_COVER_KIND_GENERATED] = "منشأ",
    [MKT_S_COVER_KIND_CUSTOM] = "مخصص",
    [MKT_S_COVER_NONE] = "لا يوجد غلاف",
    [MKT_S_BOOK_CARD_NO_AUTHOR] = "مؤلف غير معروف",
    [MKT_S_LIBRARY_VIEW_TITLE] = "عرض",
    [MKT_S_LIBRARY_VIEW_GRID] = "شبكة",
    [MKT_S_LIBRARY_VIEW_COMPACT] = "قائمة مدمجة",
    [MKT_S_LIBRARY_VIEW_DETAILED] = "قائمة مفصلة",
    [MKT_S_LIBRARY_SORT_LABEL] = "ترتيب",
    [MKT_S_LIBRARY_SORT_TITLE] = "العنوان",
    [MKT_S_LIBRARY_SORT_AUTHOR] = "المؤلف",
    [MKT_S_LIBRARY_SORT_YEAR] = "السنة",
    [MKT_S_LIBRARY_SORT_ADDED] = "تاريخ الإضافة",
    [MKT_S_LIBRARY_SORT_FILENAME] = "اسم الملف",
    [MKT_S_LIBRARY_SORT_ASC] = "تصاعدي",
    [MKT_S_LIBRARY_SORT_DESC] = "تنازلي",
    [MKT_S_LIBRARY_VIEW_SAVE_FAILED] = "تعذر حفظ تفضيل العرض.",
    [MKT_S_LIBRARY_LOADING] = "جاري التحميل...",
    [MKT_S_LIBRARY_EMPTY_TITLE] = "لا توجد كتب",
    [MKT_S_LIBRARY_EMPTY_DESC] = "استورد كتباً أو افحص مجلد المكتبة.",
    [MKT_S_LIBRARY_ERROR_TITLE] = "خطأ",
    [MKT_S_LIBRARY_ERROR_DESC] = "تعذر تحميل المكتبة.",
    [MKT_S_LIBRARY_RETRY] = "إعادة المحاولة",
    [MKT_S_LIBRARY_ROW_ADDED_FMT] = "تمت إضافة %s",
    [MKT_S_BOOK_DETAILS_TITLE] = "تفاصيل الكتاب",
    [MKT_S_BOOK_DETAILS_LOAD_FAILED] = "تعذر تحميل التفاصيل.",
    [MKT_S_BOOK_DETAILS_TITLE_LABEL] = "العنوان",
    [MKT_S_BOOK_DETAILS_AUTHORS] = "المؤلفون",
    [MKT_S_BOOK_DETAILS_PUBLISHER] = "الناشر",
    [MKT_S_BOOK_DETAILS_YEAR] = "السنة",
    [MKT_S_BOOK_DETAILS_COUNTRY] = "الدولة",
    [MKT_S_BOOK_DETAILS_LANGUAGE] = "اللغة",
    [MKT_S_BOOK_DETAILS_IDENTIFIERS] = "المعرفات",
    [MKT_S_BOOK_DETAILS_DESCRIPTION] = "الوصف",
    [MKT_S_BOOK_DETAILS_FORMAT] = "التنسيق",
    [MKT_S_BOOK_DETAILS_FILE] = "الملف",
    [MKT_S_BOOK_DETAILS_LOCATION] = "الموقع",
    [MKT_S_BOOK_DETAILS_COVER] = "الغلاف",
    [MKT_S_BOOK_DETAILS_STATUS] = "الحالة",
    [MKT_S_BOOK_DETAILS_TITLE_SOURCE] = "مصدر العنوان",
    [MKT_S_BOOK_DETAILS_STATUS_MISSING] = "مفقود",
    [MKT_S_BOOK_DETAILS_STATUS_AVAILABLE] = "متاح",
    [MKT_S_BOOK_DETAILS_UNKNOWN] = "غير معروف",
    [MKT_S_SOURCE_DOCUMENT] = "المستند",
    [MKT_S_SOURCE_USER] = "المستخدم",
    [MKT_S_SOURCE_FILENAME] = "اسم الملف",
    [MKT_S_SOURCE_CLEARED] = "تم المسح",
    [MKT_S_BOOK_DETAILS_EDIT] = "تعديل",
    [MKT_S_BOOK_DETAILS_CATEGORY] = "الفئة",
    [MKT_S_CANCEL] = "إلغاء",
    [MKT_S_DELETE] = "حذف",
    [MKT_S_CATEGORY_ERR_DEPTH] = "يمكن أن تكون الفئات بعمق 20 مستوى كحد أقصى.",
    [MKT_S_CATEGORY_ERR_EXISTS] = "يوجد مجلد بهذا الاسم بالفعل.",
    [MKT_S_CATEGORY_ERR_PERMISSION] = "تعذر تغيير المجلد (تم رفض الإذن أو قيد الاستخدام).",
    [MKT_S_CATEGORY_ERR_GENERIC] = "فشلت عملية المجلد.",
    [MKT_S_CATEGORY_CREATED] = "تم إنشاء مجلد الفئة.",
    [MKT_S_CATEGORY_RENAMED] = "تمت إعادة تسمية مجلد الفئة.",
    [MKT_S_CATEGORY_DELETED] = "تم حذف مجلد الفئة.",
    [MKT_S_CATEGORIES_UNCATEGORIZED] = "غير مصنف",
    [MKT_S_SCAN_BUTTON] = "فحص المكتبة",
    [MKT_S_SCAN_RESCAN] = "فحص مرة أخرى",
    [MKT_S_SCAN_CANCEL] = "إلغاء الفحص",
    [MKT_S_SCAN_RUNNING] = "جاري فحص المكتبة",
    [MKT_S_SCAN_PROGRESS_FMT] = "تم العثور على %d ملف كتاب حتى الآن",
    [MKT_S_SCAN_CURRENT_FMT] = "الحالي: %s",
    [MKT_S_SCAN_CANCELLED_FMT] = "تم إلغاء الفحص. تم العثور على %d ملف كتاب حتى الآن.",
    [MKT_S_SCAN_FAILED] = "تعذر إنهاء الفحص. تحقق من إمكانية الوصول إلى مجلد المكتبة.",
    [MKT_S_SCAN_ERR_START] = "تعذر بدء الفحص.",
    [MKT_S_SCAN_LAST_ERROR_FMT] = "آخر عنصر تم تخطيه: %s",
    [MKT_S_SCAN_VIEW_ERRORS] = "View scan errors",
    [MKT_S_SCAN_ERRORS_TITLE] = "Scan errors",
    [MKT_S_IMPORT_TITLE] = "استيراد الكتب",
    [MKT_S_IMPORT_DEST_LABEL] = "الوجهة",
    [MKT_S_IMPORT_DEST_ROOT] = "مجلد المكتبة (بدون فئة)",
    [MKT_S_IMPORT_MODE_COPY] = "نسخ الملفات",
    [MKT_S_IMPORT_MODE_MOVE] = "نقل الملفات",
    [MKT_S_IMPORT_DROP_TITLE] = "أسقط ملفات الكتب هنا",
    [MKT_S_IMPORT_DROP_DESC] = "PDF أو DOC أو DOCX أو EPUB، أو انقر للتصفح",
    [MKT_S_IMPORT_DIALOG_TITLE] = "استيراد الكتب",
    [MKT_S_IMPORT_DIALOG_FILTER] = "الكتب",
    [MKT_S_IMPORT_PROGRESS_LABEL] = "جاري استيراد الملفات",
    [MKT_S_IMPORT_PROGRESS_FMT] = "%d من %d ملفات تمت",
    [MKT_S_IMPORT_CURRENT_FMT] = "الحالي: %s",
    [MKT_S_IMPORT_DONE_FMT] = "اكتمل الاستيراد: %d مستورد، %d فشل، %d تم تخطيه.",
    [MKT_S_IMPORT_ERR_UNSUPPORTED] = "نوع ملف غير مدعوم. يمكن استيراد PDF و DOC و DOCX و EPUB فقط.",
    [MKT_S_IMPORT_ERR_DEST] = "مجلد الوجهة غير متاح.",
    [MKT_S_IMPORT_ERR_SOURCE] = "تعذر قراءة ملف مصدر أو لم يتم العثور عليه.",
    [MKT_S_IMPORT_ERR_PERMISSION] = "تم رفض الإذن أثناء استيراد ملف.",
    [MKT_S_IMPORT_ERR_EXISTS] = "تعذر العثور على اسم وجهة freely.",
    [MKT_S_IMPORT_ERR_IO] = "تعذر استيراد ملف.",
    [MKT_S_IMPORT_LAST_ERROR_FMT] = "آخر خطأ: %s (%s)",
    [MKT_S_IMPORT_ERR_START] = "تعذر بدء الاستيراد.",
    [MKT_S_IMPORT_CONFLICT_TITLE] = "الملف موجود بالفعل",
    [MKT_S_IMPORT_OVERWRITE] = "استبدال",
    [MKT_S_IMPORT_KEEP_BOTH] = "إضافة رقم",
    [MKT_S_SETTINGS_LIBRARY_TITLE] = "مجلد المكتبة",
    [MKT_S_DASHBOARD_TOTAL] = "إجمالي الكتب",
    [MKT_S_DASHBOARD_CATEGORIES] = "الفئات",
    [MKT_S_DASHBOARD_UNCATEGORIZED] = "غير مصنف",
    [MKT_S_DASHBOARD_MISSING] = "ملفات مفقودة",
    [MKT_S_DASHBOARD_EMPTY] = "لا توجد كتب بعد. استورد كتباً أو افحص مجلد المكتبة.",
    [MKT_S_DASHBOARD_MISSING_BADGE] = "مفقود",
    [MKT_S_BOOK_ACTIONS_TITLE] = "الإجراءات",
    [MKT_S_BOOK_OPEN] = "فتح",
    [MKT_S_BOOK_REVEAL] = "إظهار في المجلد",
    [MKT_S_BOOK_DEST_LABEL] = "الوجهة",
    [MKT_S_BOOK_MOVE] = "نقل إلى هنا",
    [MKT_S_BOOK_COPY] = "نسخ",
    [MKT_S_BOOK_CUT] = "قص",
    [MKT_S_BOOK_PASTE] = "لصق هنا",
    [MKT_S_BOOK_REMOVE] = "إزالة من المكتبة",
    [MKT_S_BOOK_DELETE_FILE] = "حذف الملف...",
    [MKT_S_BOOK_CLOSE] = "إغلاق",
    [MKT_S_BOOK_CLIPBOARD_COPY_FMT] = "تم النسخ: %s",
    [MKT_S_BOOK_CLIPBOARD_CUT_FMT] = "تم القص: %s",
    [MKT_S_BOOK_PASTE_HERE_FMT] = "لصق \"%s\" في %s",
    [MKT_S_BOOK_COPIED_MSG] = "تم نسخ الكتاب. اختر وجهة واستخدم لصق هنا.",
    [MKT_S_BOOK_CUT_MSG] = "تم قص الكتاب. اختر وجهة واستخدم لصق هنا.",
    [MKT_S_BOOK_MOVED_FMT] = "تم نقل \"%s\" إلى %s.",
    [MKT_S_BOOK_COPIED_FMT] = "تم نسخ \"%s\" إلى %s.",
    [MKT_S_BOOK_REMOVE_TITLE] = "إزالة من المكتبة؟",
    [MKT_S_BOOK_REMOVE_BUTTON] = "إزالة",
    [MKT_S_BOOK_REMOVED_FMT] = "تمت إزالة \"%s\" من المكتبة. لم يتم تغيير الملف.",
    [MKT_S_BOOK_DELETE_TITLE] = "حذف الملف نهائياً؟",
    [MKT_S_BOOK_DELETED_FMT] = "تم حذف \"%s\" من القرص.",
    [MKT_S_BOOK_BUSY] = "انتظر حتى انتهاء الفحص أو الاستيراد الحالي أولاً.",
    [MKT_S_BOOK_OPEN_FAILED_FMT] = "تعذر فتح \"%s\".",
    [MKT_S_BOOK_OP_FAILED_FMT] = "فشلت العملية: %s",
};





void mkt_strings_set_language(mkt_language lang) { g_strings_lang = lang; }


mkt_language mkt_strings_language(void) { return g_strings_lang; }





const char *mkt_tr(mkt_string_id id) {


    if (id < 0 || id >= MKT_S_COUNT) return "";


    if (g_strings_lang == MKT_LANG_AR && g_strings_ar[id]) return g_strings_ar[id];


    return g_strings_en[id] ? g_strings_en[id] : "";


}


