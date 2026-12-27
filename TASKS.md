# TASKS.md — Maktabati (مكتبتي)

## Agent execution rule

**Execute exactly one task at a time, in order. After each task, show the user the changes and test/build results, then stop and wait for explicit approval before proceeding.**

Do not start the next task automatically. Update the status of only the task currently being worked on. A task is not complete until its acceptance criteria are met and the user has reviewed it.

### Status legend

- `[ ]` Not started
- `[~]` In progress
- `[x]` Implemented, tested, and reviewed by the user
- `[!]` Blocked / needs a decision

---

## Phase 0 — Understand and baseline the existing project

### [x] T00 — Inspect the existing Hello World project and CUI

**Goal:** Understand the actual starting point before modifying anything.

Tasks:
- Read `build_deps\cui-src\CLAUDE.md` from the application root.
- Inspect the existing Hello World application, source tree, CMake files, compiler settings, dependency setup, and current build process.
- Identify the language standard, supported platforms, CUI version/API, and available testing setup.
- Build and run the untouched Hello World app if possible.
- Record the existing baseline and any warnings or issues.

Acceptance criteria:
- The agent can explain the current project structure and build/run commands.
- The local CUI guide has been read and its relevant conventions are understood.
- The existing app builds and runs, or any baseline blocker is documented.
- No source code or vendored dependency has been changed.

**Stop for user review and approval.**

### [x] T01 — Agree on architecture and technical decisions

**Goal:** Define a maintainable implementation plan that fits the existing project.

Tasks:
- Propose the source/module structure and explain responsibilities.
- Propose the SQLite schema and migration strategy at a high level.
- Define the library-root and filesystem-category model.
- Identify required format libraries/tools for PDF, DOC, DOCX, and EPUB metadata/cover extraction.
- Check licenses, platform support, maintenance, and dependency footprint before recommending libraries.
- Define app-data/database/cache locations for the target OS, and identify any cross-platform implications.
- Decide how search will work, including whether SQLite FTS5 is available.
- Identify risks, open questions, and decisions requiring user approval.

Acceptance criteria:
- Architecture and dependency proposal is documented.
- No unnecessary dependency is added.
- File-system and database responsibilities are clearly separated.
- Important trade-offs are presented to the user.

**Stop for user review and approval.**

---

## Phase 1 — Foundation

### [x] T02 — Establish application structure and build configuration

**Goal:** Turn the existing Hello World into a clean application foundation without breaking CUI.

Tasks:
- Add the agreed source/module structure.
- Keep the existing CUI integration and CMake workflow working.
- Add clear application entry/lifecycle and basic configuration handling.
- Add a consistent error/logging approach suitable for a local desktop application.
- Add a minimal About/credits foundation if it fits without introducing unrelated UI work.

Acceptance criteria:
- CMake configures and builds successfully.
- The app launches using the existing CUI setup.
- No business logic is placed in the UI entry point.
- Existing Hello World functionality is preserved where relevant.

**Stop for user review and approval.**

### [x] T03 — Add SQLite storage and schema migrations

**Goal:** Create reliable local persistence.

Tasks:
- Add SQLite connection and error handling.
- Add versioned schema migrations.
- Create initial tables for library settings, books/files, categories, authors, publishers, tags, collections, reading lists, progress, and notes as agreed in T01.
- Add foreign keys, constraints, and initial indexes.
- Add repository/data-access interfaces and transaction helpers.
- Define database backup and recovery approach.

Acceptance criteria:
- Database is created in the agreed app-data location.
- Migrations work from a clean database and can be applied repeatedly safely.
- Foreign-key enforcement and transaction behavior are tested.
- No UI code directly executes SQL.

**Stop for user review and approval.**

### [x] T04 — Build the application shell and navigation

**Goal:** Establish the main visual structure using documented CUI APIs.

Tasks:
- Build the main window layout.
- Add a persistent sidebar and main content area.
- Add navigation placeholders for Library, Categories, Collections, Reading List, Currently Reading, Tags, Authors, Publishers, and Settings.
- Display the app brand as `مكتبتي`.
- Add a consistent visual system: spacing, typography, colors, icons, selected/hover/focus states, and reusable UI patterns.
- Add responsive behavior for window resizing supported by CUI.

Acceptance criteria:
- The app opens into a coherent shell rather than the Hello World screen.
- Sidebar navigation changes the active view or placeholder content.
- Layout remains usable when resized.
- All CUI usage follows the local documentation.

**Stop for user review and approval.**

---

## Phase 2 — Library and filesystem

### [x] T05 — Configure the library root and category folders

**Goal:** Make real filesystem folders the source of category placement.

Tasks:
- Let the user select a library root folder.
- Persist the configured root.
- Display its category/subfolder hierarchy.
- Create, rename, and delete category folders with safe confirmation and clear consequences.
- Define behavior for non-empty category deletion (never silently delete contained books).
- Handle inaccessible paths and invalid roots.

Acceptance criteria:
- Selecting a root and restarting the app preserves the setting.
- Creating/renaming a category changes the real directory.
- Deleting a category cannot silently delete book files.
- Unicode folder names and common filesystem errors are handled.

**Stop for user review and approval.**

### [x] T06 — Implement asynchronous library scanning

**Goal:** Discover supported book files in the selected library root.

Tasks:
- Recursively discover `.pdf`, `.doc`, `.docx`, and `.epub`, case-insensitively.
- Scan without freezing the UI.
- Show progress, discovered count, current activity, and errors.
- Support cancellation and retry.
- Avoid following links outside the root unless an explicit policy has been approved.
- Persist discovered file records and reconcile missing files.
- Make repeat scans incremental where possible.

Acceptance criteria:
- A test folder with nested directories and mixed-case extensions is scanned correctly.
- Unsupported files are ignored.
- One corrupt or inaccessible file does not stop the scan.
- The UI remains responsive and scan progress is visible.
- Repeated scans do not create duplicate database records.

**Stop for user review and approval.**

### [x] T07 — Import books using file picker and drag-and-drop

**Goal:** Let users add documents to a selected category.

Tasks:
- Add file-dialog import.
- Add drag-and-drop import where supported by CUI/platform integration.
- Make copy versus move behavior explicit.
- Validate supported extensions and destination category.
- Handle filename collisions safely.
- Add progress and error reporting for multiple-file imports.

Acceptance criteria:
- Importing places the actual document in the selected category folder.
- Copy and move semantics are clear and correct.
- Existing destination files are never silently overwritten.
- Failed imports preserve the original source file.
- Imported files appear in the library after successful indexing.

**Stop for user review and approval.**

### [x] T08 — Implement safe book file operations

**Goal:** Allow users to reorganize books from inside the app.

Tasks:
- Add move between categories.
- Add copy, cut, and paste behavior.
- Add drag-and-drop between category views where supported.
- Add reveal/open-in-file-manager and open-with-default-application actions.
- Add collision handling, cross-volume handling, permission errors, and recoverable failure behavior.
- Distinguish “remove from library” from “delete file”.
- Reconcile database paths only after successful filesystem operations.

Acceptance criteria:
- Moving a book changes its real folder location and keeps its metadata linked.
- Copying creates a separate file record without corrupting the original.
- Cut/paste and drag/drop use the same safe operation rules.
- Removing from the library does not delete the underlying file unless the user explicitly chooses file deletion and confirms.
- Failure cases leave the DB and filesystem consistent or clearly recoverable.

**Stop for user review and approval.**

---

## Phase 3 — Book details, metadata, and covers

### [x] T09 — Add document metadata extraction

**Goal:** Extract useful metadata from supported formats.

Tasks:
- Read title, author(s), publisher, publication date/year, language, identifiers, subject/description, and other available fields.
- Implement format-specific extraction for PDF, DOC, DOCX, and EPUB using the approved dependencies.
- Preserve raw/extracted values and distinguish missing values from inferred values.
- Handle malformed, encrypted, password-protected, and unsupported documents gracefully.
- Avoid repeated extraction for unchanged files.

Acceptance criteria:
- Test fixtures for each format produce expected metadata where present.
- Missing metadata is not fabricated.
- Failures are isolated to the affected file.
- Rescanning unchanged files does not needlessly repeat expensive extraction.

**Stop for user review and approval.**

### [x] T10 — Add cover extraction, generated covers, and custom covers

**Goal:** Make the library visually scannable.

Tasks:
- Extract EPUB declared cover images where available.
- Extract a useful first-page/cover preview from PDF where practical.
- Extract DOC/DOCX preview or first-page image where practical.
- Generate a title-based fallback cover when extraction fails.
- Allow users to choose or replace a custom cover.
- Store covers/thumbnails in an app-managed cache or asset location.
- Preserve manually selected covers during rescans.
- Add thumbnail sizing/caching suitable for grid performance.

Acceptance criteria:
- Each supported format has a tested cover path or a clearly documented fallback.
- A book without an extractable cover displays a readable generated cover.
- Users can set a custom cover and it persists after restart/rescan.
- Cover failures do not prevent a book from being indexed.

**Stop for user review and approval.**

### [x] T11 — Build book details and metadata editing

**Goal:** Let users inspect and edit their catalogue.

Tasks:
- Add a book details view/panel.
- Display file format, category/path, cover, title, authors, publisher, year, country, language, identifiers, and description where available.
- Add editable app metadata.
- Add reusable author and publisher creation/editing and book associations.
- Distinguish app-only metadata edits from metadata written back to the document.
- Do not write metadata back to source documents until the behavior and safety are implemented and clearly confirmed.

Acceptance criteria:
- Users can edit and save the supported metadata fields.
- Authors and publishers can be reused across books.
- Metadata changes persist after restart.
- The UI clearly indicates the source and status of metadata.
- Source files are not silently rewritten.

**Stop for user review and approval.**

---

## Phase 4 — Library browsing and search

### [x] T12 - Add list, detailed-list, and grid views

**Goal:** Make browsing comfortable for large libraries.

Tasks:
- Add compact list and detailed list modes.
- Add cover grid mode.
- Add a view-mode switcher and persist the user's preference.
- Show relevant book information without overcrowding.
- Add sorting and pagination/virtualization or another scalable rendering strategy supported by CUI.
- Add loading, empty, and error states.

Acceptance criteria:
- Users can switch between views.
- The selected view persists after restart.
- Large libraries do not require rendering every book at once.
- Covers and metadata are displayed consistently.

**Stop for user review and approval.**

### [x] T13 - Implement fast search and combined filtering

**Goal:** Make it easy to find a book in a library of 8,000+ books.

Tasks:
- Search title, filename, author, publisher, tags, category, collection, description/subject, year, country, and identifiers where indexed.
- Implement appropriate full-text indexing (FTS5 if available) and a safe fallback if not.
- Add combined filters for category, author, publisher, tag, collection, format, year, country, reading status, and progress.
- Add sorting, active filter chips, and clear-all.
- Add sensible ranking, partial matching, and Unicode handling.
- Debounce input appropriately and keep queries parameterized.
- Benchmark with at least 8,000 synthetic book records and report measurements.

Acceptance criteria:
- Search returns relevant results across the agreed fields.
- Combined filters behave correctly.
- Unicode, punctuation, partial matches, and empty queries are tested.
- Search remains responsive with 8,000+ records on the development machine.
- Performance claims include measured results and test conditions.

**Stop for user review and approval.**

### [~] T14 — Add contextual actions and keyboard usability

**Goal:** Make common organization tasks quick and discoverable.

Tasks:
- Add context menus and actions for open, reveal, edit, change cover, tag, collect, move, copy, cut, paste, and remove from library.
- Add keyboard shortcuts for common actions.
- Add visible focus states and keyboard navigation.
- Add tooltips and confirmation dialogs where appropriate.
- Ensure all drag-only actions have a keyboard/menu alternative.

Acceptance criteria:
- Common actions are available from the book list/grid and details view where appropriate.
- Keyboard alternatives exist for key workflows.
- Destructive actions are clearly distinguished and confirmed.
- UI feedback makes action results clear.

**Stop for user review and approval.**

---

## Phase 5 — Organization features

### [x] T15 — Add tags

**Goal:** Support flexible, multi-dimensional organization beyond folders.

Tasks:
- Create, rename, and delete tags.
- Assign/remove multiple tags per book.
- Browse books by tag.
- Add tag filtering and search.
- Handle duplicate tag names and unused tags consistently.

Acceptance criteria:
- A book can have multiple tags.
- Tags do not move or rename files.
- Tag assignments persist and can be filtered/searched.

**Stop for user review and approval.**

### [x] T16 — Add custom collections

**Goal:** Let users group books without changing filesystem placement.

Tasks:
- Create, rename, and delete collections.
- Add/remove books from multiple collections.
- Browse collection contents.
- Add collection filtering/search.
- Keep collections independent of category folders.

Acceptance criteria:
- A book can belong to multiple collections.
- Collection changes do not move source files.
- Collection data persists and is searchable.

**Stop for user review and approval.**

### [!] T17 — Add reading lists and reading statuses

**Goal:** Help users plan what to read.

Tasks:
- Add statuses such as Must Read, Future Reads/Want to Read, Currently Reading, Paused, Completed, and Dropped.
- Add user-created reading lists.
- Support organization by time, topic, and point of interest.
- Add list ordering and optional priority.
- Add views for Currently Reading and other useful reading-list groupings.

Acceptance criteria:
- Users can change reading status and create custom reading lists.
- A book can be included in a suitable custom list without changing its category.
- Reading lists and statuses persist and can be filtered.

**Stop for user review and approval.**

### [x] T18 — Add reading progress tracking

**Goal:** Track where the user is in each book.

Tasks:
- Store progress in a format-aware way.
- Support PDF page/total page when available.
- Support EPUB chapter/position/percentage where available.
- Support percentage or manually entered position for DOC/DOCX where reliable page tracking is unavailable.
- Add started, last-read, and completed dates.
- Add manual progress update and mark-complete actions.
- Display progress in list, grid, and details views where it fits.

Acceptance criteria:
- Progress can be set, updated, and persisted.
- Progress display is clear and format-aware.
- Completion updates the reading status appropriately without losing history.
- Unsupported position tracking is communicated honestly.

**Stop for user review and approval.**

### [x] T19 — Add book notes and points of interest

**Goal:** Let users keep personal notes connected to their books.

Tasks:
- Add multiple notes per book.
- Support note title, body, creation/update timestamps.
- Allow optional page/chapter/position reference.
- Add notes list/editor in book details.
- Add search across note text if practical and approved in the search design.

Acceptance criteria:
- Users can create, edit, and delete notes.
- Notes remain attached to the correct book after a file move.
- Notes persist after restart.
- Optional points of interest can be displayed and navigated within the app.

**Stop for user review and approval.**

### [x] T20 — Add author, publisher, country, and year browsing

**Goal:** Make metadata useful for exploration and organization.

Tasks:
- Add dedicated author and publisher views.
- Show associated books and useful counts.
- Add country and year filters/browse views.
- Add sorting and search for these entities.
- Add duplicate-resolution/merge behavior for authors and publishers if needed.

Acceptance criteria:
- Users can browse books by author and publisher.
- Country and year are filterable and searchable.
- Entity edits are reflected consistently across associated books.
- No unsupported country or publication facts are invented.

**Stop for user review and approval.**

---

## Phase 6 — Polish, localization, and release readiness

### [x] T21 — Add settings, data management, and recovery tools

**Goal:** Make the local-first application manageable and safe.

Tasks:
- Add settings for library root, scanning, view preferences, and app behavior.
- Add rescan/reindex controls and scan history/status.
- Add database backup/restore or a clearly documented backup workflow.
- Add cache management.
- Add missing-file relink and library-root change workflows.
- Explain where documents, database, covers, and settings are stored.

Acceptance criteria:
- Settings persist.
- Users can rescan and recover missing paths.
- Backup/recovery behavior is documented and tested.
- Cache cleanup does not delete original documents or user-selected source covers.

**Stop for user review and approval.**

### [x] T22 — Add About, creator attribution, and dynamic copyright

**Goal:** Give the app clear identity and creator credit.

Tasks:
- Add an About view/dialog.
- Display `مكتبتي`.
- Display “Made by Anes Diaf”.
- Display `©` with the current year calculated dynamically at runtime.
- Show application version and third-party notices where available.

Acceptance criteria:
- Creator attribution is visible.
- Copyright year changes automatically with the system year.
- No year is hard-coded into the displayed copyright string.

**Stop for user review and approval.**

### [x] T23 — Prepare localization architecture (English first)

**Goal:** Prepare the codebase for Arabic without shipping incomplete localization.

Tasks:
- Centralize user-facing strings.
- Separate stable internal identifiers from translated labels.
- Review layout code for future RTL compatibility.
- Keep English as the complete and tested first language.
- Document the localization process.

Acceptance criteria:
- User-facing strings are not scattered throughout business logic.
- English UI is complete for implemented features.
- No partially translated Arabic UI is presented as complete.

**Stop for user review and approval.**

### [x] T24 — Implement Arabic localization and RTL support

**Goal:** Add a complete Arabic UI in a dedicated, testable phase.

Tasks:
- Translate all user-facing strings into clear Arabic.
- Display Arabic correctly with appropriate fonts and text shaping.
- Implement RTL layout and direction-aware navigation/alignment.
- Verify mixed Arabic/English text, filenames, paths, numbers, and metadata.
- Add a language selector and persist the chosen language.

Acceptance criteria:
- Users can switch between English and Arabic.
- Arabic layouts are genuinely RTL, not merely translated labels.
- Mixed-direction content remains readable.
- Both languages are tested across all implemented screens.

**Stop for user review and approval.**

### [~] T25 — Performance, reliability, and security pass

**Goal:** Validate the application against realistic libraries and failure conditions.

Tasks:
- Benchmark scanning, metadata extraction, cover generation, search, and browsing.
- Test with at least 8,000 books and a larger synthetic dataset if practical.
- Profile memory use and UI responsiveness.
- Test corrupt, encrypted, duplicate, missing, locked, and inaccessible files.
- Test interrupted operations and database recovery.
- Review path validation, SQL parameterization, untrusted document parsing, and dependency vulnerabilities.
- Fix issues found and document remaining limitations.

Acceptance criteria:
- Results and test conditions are documented.
- No known critical data-loss issue remains.
- Long-running operations do not freeze the UI.
- Failures are reported and recoverable where practical.

**Stop for user review and approval.**

### [x] T26 — Documentation, packaging, and open-source release preparation

**Goal:** Prepare a reproducible project that others can build and use.

Tasks:
- Write/update README with overview, screenshots, supported formats/platforms, build/run instructions, and known limitations.
- Document dependencies and their licenses.
- Add contribution/development guidance.
- Add packaging/install instructions for supported platforms.
- Add crash/error reporting guidance without introducing telemetry.
- Ask the user to choose/confirm the open-source license before adding one.
- Verify a clean build from documented instructions.

Acceptance criteria:
- A new developer can follow the documented setup and build process.
- Dependency/license notices are complete.
- Packaging is tested for the supported target platform(s).
- No license is invented or selected without user approval.
- Release limitations are stated clearly.

**Stop for user review and approval.**

---

### [x] T27 — Build custom CUI components (book cards, category shelf)

**Goal:** Build reusable custom CUI components for the main library visuals, using the documented custom components tools (`cui_canvas`, drawing API, `cui_state`, animation, focus and wheel input).

Tasks:
- Build a custom book card component (cover, title, author, status/badges) for grid/list views.
- Build a category "little shelf" component for the Categories page.
- Add keyboard focus, focus ring, hover and disabled states where they apply.
- Keep paint data in frame memory and free owned resources with `cui_state_on_free`.
- Add other custom components only where built-in composition is not enough.

Acceptance criteria:
- Book cards and category shelves render consistently with the design system.
- Keyboard focus and interaction states follow CUI custom component rules.
- Components are reusable across pages.
- No vendored CUI files are modified.

**Stop for user review and approval.**

---

## Phase 7 — First-start scanning performance

### [x] T28 — Fast discovery pass (no metadata, no covers)

**Goal:** Walk the library and insert or update book rows only, without reading metadata or generating covers.

Tasks:
- Split the scanner into a discovery pass and an enrichment pass.
- Add `mkt_scan_discover` and `mkt_scan_enrich` to the scanner API.
- Keep `mkt_scan_library` running discovery then enrichment for compatibility.
- Clear `metadata_checked_at` for changed files so enrichment re-reads them.

Acceptance criteria:
- Discovery inserts rows without metadata or covers.
- Repeated scans create no duplicates.
- Cancelled discovery keeps found rows and marks nothing missing.
- Existing scan, metadata, and cover tests still pass.

**Stop for user review and approval.**

### [x] T29 — Incremental UI refresh during scan

**Goal:** Refresh the library view after each committed batch.

Acceptance criteria:
- Book count grows while the scan runs.
- No repeated full reloads.
- Final refresh runs once.

**Stop for user review and approval.**

### [x] T31 — Enrichment pass (metadata + covers)

**Goal:** A second, cancellable pass that reads metadata and extracts covers.

Acceptance criteria:
- Progress is reported.
- Cancel keeps progress.
- Resuming works after restart.
- One bad file does not stop the pass.

**Stop for user review and approval.**

### [x] T32 — Progress batching

**Goal:** Notify the UI every 100 files or 100 ms instead of per file.

Acceptance criteria:
- Scan report still updates.
- UI stays responsive.
- Final report is correct.

**Stop for user review and approval.**

### [x] T33 — Scan benchmark (8,000 empty PDF files: 129.96 s, 61.6 files/s)

**Goal:** Add a test with 8,000+ synthetic files reporting discovery, metadata, and cover times.

Acceptance criteria:
- Test prints timings.
- Results are documented.
- No fixed threshold failure.

**Stop for user review and approval.**

### [x] T34 — Long-path handling on Windows

**Goal:** Use `\\?\` prefixes for paths over 260 characters.

Acceptance criteria:
- A deep path test passes.
- No regression in existing scan tests.

**Stop for user review and approval.**

### [x] T35 — Cross-platform directory walk

**Goal:** Implement POSIX scanning for macOS/Linux.

Acceptance criteria:
- Scan works on a POSIX build.
- Symlinks are still skipped.

**Stop for user review and approval.**

### [x] T36 — Scan error summary

**Goal:** Show error count plus a "view scan errors" action.

Acceptance criteria:
- UI shows the count.
- Errors list matches the `scan_errors` table.

**Stop for user review and approval.**

### [x] T37 — Watcher coordination during scan

**Goal:** Pause or deduplicate watcher events while a scan runs.

Acceptance criteria:
- No duplicate imports.
- Watcher resumes after scan.

**Stop for user review and approval.**

### [x] T38 — UI font selection (English and Arabic, download on demand)

**Goal:** Let the user pick a UI font separately for English and Arabic from a
curated list of Google Fonts. Fonts are downloaded only when chosen and cached
in app data. Falls back to system fonts on failure or offline. Documented in
`FONTS.md`.

Tasks:
- Add a small platform HTTP download helper (requires user approval for the new
  network dependency).
- Add settings keys `font_en` and `font_ar` and persist the selection.
- Add two selectors in `Settings → Appearance`: Font (English), Font (Arabic).
- Download the chosen family on selection, cache it under
  `<app data>/fonts/<family>/`, and mark it selected only after success.
- Load the cached file with `cui_font_load_file` and apply it with
  `cui_font_set_role` for `CUI_FONT_BODY`, `CUI_FONT_MEDIUM`, and
  `CUI_FONT_DISPLAY`; keep the other language's font as a fallback.
- Apply the chosen fonts at startup and immediately on change.
- Fall back to the existing system-font logic (`mkt_ui_init_fonts`) and log a
  warning when the cached file is missing, the download fails, or offline.
- Show download progress and a retryable error in the UI.
- Document the source and OFL 1.1 license in `third_party/NOTICE.md`.

Acceptance criteria:
- User can select an English font and an Arabic font independently.
- Selections persist across restarts.
- A chosen font downloads and renders after a successful download.
- App keeps working (system font fallback) when offline or on download failure.
- No regression in Arabic brand rendering.

**Stop for user review and approval.**

## Phase 8 — Grouping books in category pages

### [ ] T39 — Group books by sub-category in category page

**Goal:** Let the user group the books shown in a category page by their direct sub-category.

Tasks:
- Add a "Group by" control in the category page with options: None, Sub-category.
- In list view, render a heading per direct sub-category and its books under it.
- In grid view, render the same grouping.
- When "None" is selected, keep the current flat list/grid.
- Keep grouping in-memory; do not change database storage.

Acceptance criteria:
- User can switch between flat and grouped views.
- Books appear under the correct sub-category heading.
- Counts match the flat view.
- No regression in click, double-click, and context menu behavior.

**Stop for user review and approval.**

### [ ] T40 — Group books by collection in category page

**Goal:** Let the user group the books shown in a category page by collection.

Tasks:
- Extend the "Group by" control with a Collection option.
- Load collection membership for the displayed books.
- Render a heading per collection and its books under it.
- Handle books that belong to no collection and to multiple collections.

Acceptance criteria:
- Grouping by collection works in list and grid views.
- Books in multiple collections appear in each relevant group.
- Performance remains acceptable for large categories.

**Stop for user review and approval.**

### [ ] T41 — Group books by tag (topic) in category page

**Goal:** Let the user group the books shown in a category page by tag.

Tasks:
- Extend the "Group by" control with a Tag option.
- Load tag membership for the displayed books.
- Render a heading per tag and its books under it.
- Handle books with no tags and with multiple tags.

Acceptance criteria:
- Grouping by tag works in list and grid views.
- Books with multiple tags appear in each relevant group.
- Performance remains acceptable for large categories.

**Stop for user review and approval.**

### [ ] T42 — Persist and document grouping preference

**Goal:** Remember the chosen grouping and document it.

Tasks:
- Persist the "Group by" choice in settings.
- Restore it at startup.
- Document the grouping options in the README and user guidance.

Acceptance criteria:
- The chosen grouping persists across restarts.
- Documentation describes the available grouping options.

**Stop for user review and approval.**

---

## Future ideas — Not approved for implementation

Do not implement these unless the user asks for them and approves a task:
- Built-in PDF/EPUB/document reader.
- Cloud sync, accounts, or multi-device synchronization.
- OCR for scanned books.
- AI-generated summaries, semantic search, or recommendations.
- Automatic online metadata lookup.
- Mobile application.
- Network sharing or multi-user libraries.
- Reading statistics dashboards beyond the agreed progress features.
