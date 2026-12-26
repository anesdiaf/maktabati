# AGENTS.md — Maktabati (مكتبتي)

## 1. Project identity

- **Project / repository name:** `maktabati`
- **Application name shown in the UI:** `مكتبتي`
- **English development name:** `Maktabati` / `maktabati` for CMake targets, source directories, repository names, namespaces, build artifacts, and technical documentation.
- **Purpose:** A free-to-use, open-source desktop application for discovering, cataloguing, organizing, searching, and tracking a personal digital book library.
- **Creator attribution:** Anes Diaf.
- **Primary UI technology:** CUI — https://github.com/yappologistic/CUI
- **Database:** SQLite.
- **Initial supported formats:** PDF, DOC, DOCX, and EPUB.
- **Initial UI language:** English during development. Arabic localization and right-to-left (RTL) layout are a later, explicitly planned phase. The visible product name remains `مكتبتي`.

The user already has a working, minimal CUI Hello World application. **Extend the existing project; do not replace it with a new scaffold or rebuild the application from scratch.**

## 2. Mandatory first reading: CUI documentation

Before changing any code, read:

`build/_deps/cui-src/CLAUDE.md`

This file is inside the application root. Treat it as the primary project-specific guide to the checked-out CUI version. Also inspect the existing Hello World source, CMake configuration, dependency setup, and repository structure.

- Use APIs and patterns supported by the actual checked-out CUI version.
- Do not assume CUI APIs from memory, online examples, or another version.
- Do not invent CUI functions, widgets, event names, layout behavior, or build options.
- If the local documentation is missing, unreadable, or conflicts with the code, stop and report the issue before proceeding.
- Do not modify vendored CUI files or generated dependency sources unless the user explicitly approves it.

## 3. Non-negotiable agent workflow: one task per approval

Work through `TASKS.md` **strictly in order, one task at a time**.

For every task:

1. Identify the task ID and restate its goal and acceptance criteria.
2. Inspect the relevant existing code and dependencies before editing.
3. Make only the changes needed for the current task. Avoid unrelated refactors and speculative features.
4. Build and run the relevant checks. Fix regressions introduced by the task.
5. Show the user what changed:
   - files created, modified, or removed;
   - important implementation decisions;
   - visible behavior and how to test it;
   - build/test results, including any failures or limitations;
   - screenshots or a concise UI walkthrough when a visible UI change is involved and the environment supports it.
6. Summarize what is complete and what remains.
7. **STOP and wait for the user's explicit approval before starting the next task.**

Never continue automatically, even if the next task looks small or is a natural continuation. Do not batch multiple task IDs into one implementation step. If a task is too large, propose a clear subtask breakdown and ask for approval before changing scope. If blocked, explain the blocker and wait for direction rather than silently skipping the task.

The user may request changes to the current task. Apply those changes within the current task, re-test, and show the updated result. Approval to proceed applies only to the next task.

## 4. Product principles

- Local-first: the user's files remain on their own storage; the app should work without an account or cloud service.
- File-system transparency: categories correspond to real folders, and moving/importing books changes the actual files on disk.
- Safe by default: never silently delete, overwrite, rename, or move a user's source files.
- Search-first usability: users with thousands of books must be able to find a book quickly.
- Fast and responsive: scanning, metadata extraction, cover generation, and indexing must not freeze the UI.
- Explicit state: show scanning, indexing, missing-file, unsupported-file, duplicate, and error states clearly.
- Extensible data model: support tags, authors, publishers, collections, reading lists, progress, notes, and future metadata without fragile schema changes.
- Accessible and consistent UI: keyboard navigation, visible focus, sensible empty states, readable typography, consistent spacing, and useful tooltips.
- No feature should depend on a paid service. The application is free-to-use and intended to be open-source.

## 5. Architecture and implementation guidance

First inspect the current project and choose a design that fits its existing language, CMake setup, and CUI integration. Do not impose a new architecture without checking the current code.

Prefer clear separation of responsibilities. A reasonable target structure (adapt it to the existing project rather than blindly creating every directory) is:

- `src/app/` — application entry point, lifecycle, app state, and composition.
- `src/ui/` — CUI views, reusable widgets, navigation, dialogs, and view models/controllers as appropriate.
- `src/core/` — domain models and business rules.
- `src/library/` — library scanning, file operations, path handling, and filesystem monitoring.
- `src/metadata/` — format-specific metadata readers/writers and cover extraction.
- `src/search/` — indexing, query parsing, ranking, and filtering.
- `src/storage/` — SQLite connection, migrations, repositories, and persistence.
- `src/reading/` — reading lists, progress, and notes.
- `src/platform/` — operating-system-specific dialogs, file operations, and integration.
- `resources/` — icons, fonts, and other app assets.
- `tests/` — unit, integration, and regression tests.

Use the existing project conventions if they differ. Keep UI code separate from file-system and database logic. Prefer small components and explicit interfaces over a large monolithic application class.

### CMake and dependencies

- Keep CMake as the build system.
- Use the existing dependency-management approach and preserve the working CUI setup.
- Pin or otherwise make dependency versions reproducible where the project already supports it.
- Avoid adding dependencies unless they solve a real requirement. Explain the purpose, license, maintenance status, and platform implications of each new dependency.
- Keep third-party code and licenses clearly documented.
- Do not modify `build/_deps/cui-src` to work around application-level problems.
- Ensure clean configure/build instructions are documented.

### SQLite and persistence

- Use SQLite as the authoritative store for app-managed metadata and organization data.
- Use schema migrations from the beginning; do not rely on an unversioned one-off schema.
- Use prepared statements and transactions for database operations.
- Add appropriate indexes for common search and filtering paths.
- Enable foreign-key enforcement and handle database errors explicitly.
- Keep database access out of UI rendering code.
- Store paths in a portable, well-defined form and handle Unicode paths.
- The database is an index and app-data store, **not a replacement for the user's original documents**.
- Define backup/export behavior and database recovery expectations before a release.

### Filesystem is the source of truth for category placement

- The user selects a library root folder.
- Each category is a real directory beneath the configured library root. Creating or renaming a category in the app creates or renames that directory.
- Importing a file through a file picker or drag-and-drop copies or moves it into the selected category according to an explicit user choice.
- Moving a book between categories moves the underlying document file to the destination category folder.
- Cut/paste and drag-and-drop should use the same safe file-operation service and validation rules.
- Never delete a source file during import unless the user explicitly chooses a move operation and confirms the consequences.
- Prevent accidental overwrite. If a destination filename already exists, offer safe choices such as cancel, keep both with a collision-safe filename, or explicitly replace after confirmation.
- Handle cross-volume moves, permissions, locked files, long paths, Unicode names, interrupted operations, and partial failures.
- Update the database only after the filesystem operation succeeds, or use a recoverable operation strategy so the DB and filesystem cannot silently diverge.
- Do not follow directory symlinks/reparse points outside the selected root without an explicit, documented policy.
- Detect missing and externally moved files and provide a repair/relink workflow.
- Do not assume that every file in the root is a book. Scan only supported extensions, case-insensitively.

### Scanning and indexing

- Scanning must be asynchronous and cancellable.
- Show progress, current activity, counts, and actionable errors without blocking interaction.
- Support an initial recursive scan and subsequent incremental rescans.
- Avoid repeatedly extracting unchanged metadata and covers. Use file identity/path plus size and modification time, with stronger content fingerprints where justified.
- Detect duplicates carefully; distinguish identical content from merely matching titles or filenames.
- Make scans resilient to corrupt, encrypted, password-protected, incomplete, or unsupported documents.
- Never let one bad document terminate the whole scan.
- Provide pause/cancel where practical and a clear way to retry failures.
- Consider a filesystem watcher only after the basic scan/rescan design is reliable; watchers must be treated as hints, not as the only source of truth.

### Document formats, metadata, and covers

- Support PDF, DOC, DOCX, and EPUB.
- Read metadata when available, including title, authors, publisher, publication date/year, language, identifiers, and description/subject where supported.
- Metadata availability differs by format. Do not fabricate values. Preserve unknown fields and show when a value is inferred from a filename rather than read from the document.
- Allow users to edit app metadata for every book, including title, authors, publisher, year, country, and other useful fields.
- Where technically safe and supported, allow writing edited metadata back to the document. Clearly distinguish **app-only metadata** from **metadata written to the file**. Do not silently rewrite source documents.
- Authors and publishers must be reusable entities: create, edit, merge/resolve duplicates, and browse books associated with each.
- Country and year should be searchable/filterable fields. Do not infer a country without evidence; allow manual entry.
- Prefer extracting a useful default cover/page image from the document:
  - EPUB: use its declared cover or cover image when available.
  - PDF: use the first meaningful page or a suitable embedded image/cover when practical.
  - DOC/DOCX: use a supported preview/thumbnail or first-page rendering when practical.
- If extraction fails or produces no suitable cover, show a generated cover with the book title and optional author text.
- Let users select or replace a cover image manually. Preserve the chosen image and do not overwrite it during routine rescans.
- Generate thumbnails and cache them. Avoid decoding full-size images repeatedly in grid views.
- Treat document parsing and image decoding as untrusted-input boundaries; handle malformed files and resource limits safely.

### Search and filtering

Search is a core feature and must be designed for a library of at least 8,000 books, with room to scale substantially beyond that.

- Search across title, filename, authors, publisher, tags, categories, collections, description/subject, year, country, and identifiers where available.
- Support partial text matching and sensible ranking; exact title/author matches should rank above weak matches.
- Provide filters that can be combined, including category, author, publisher, tag, collection, format, year, country, reading status, and progress state.
- Make sorting available for title, author, year, date added, last opened/updated, and reading progress where applicable.
- Provide useful empty and no-results states, a clear-filters action, and visible active filter chips.
- Debounce interactive search input appropriately, but do not make results feel delayed.
- Evaluate SQLite FTS5 availability in the actual build environment. If available and appropriate, use it for full-text indexing; otherwise implement a documented fallback.
- Keep search queries parameterized. Never build SQL by concatenating user input.
- Measure performance with a representative test library, including 8,000+ records. Do not claim search is optimized without measurements.

### Reading, progress, notes, and collections

- Provide reading statuses such as `Must Read`, `Want to Read` / `Future Reads`, `Currently Reading`, `Paused`, `Completed`, and `Dropped`. Final wording can be refined during UI design.
- Support reading lists organized by time, topic, and point of interest. Users should be able to create and name their own lists.
- Support reading progress with a format-aware position:
  - PDF: page number and total pages when available.
  - EPUB: chapter/position or percentage where available.
  - DOC/DOCX: percentage or a user-entered position if reliable page tracking is unavailable.
- Let users manually update progress and mark a book complete.
- Track useful dates such as started, last read, and completed, without requiring the user to fill every field.
- Let users create custom collections and add a book to multiple collections without moving its file. Collections are logical groupings; categories remain filesystem folders.
- Let users create, edit, and delete tags, and assign multiple tags to a book.
- Let users attach multiple notes to a book. Notes should support a title, body, timestamps, and optional point-of-interest/page/chapter reference.
- Clearly distinguish a note from document metadata and reading progress.
- Do not promise in-app document reading in the initial scope unless a later task explicitly adds a reader.

## 6. UI and UX requirements

- The application UI displays the name `مكتبتي`. Use English for development identifiers and technical naming.
- Use a persistent sidebar for primary navigation. Candidate sections:
  - Library / All Books
  - Categories (filesystem folders)
  - Collections
  - Reading List
  - Currently Reading
  - Tags
  - Authors
  - Publishers
  - Recently Added / Recently Opened
  - Settings
- The main content area should support multiple library presentation modes:
  - compact list/table;
  - detailed list;
  - grid with covers;
  - other layouts only where they add clear value.
- Provide a view-mode switcher and remember the user's preferred view.
- Provide a consistent book item/card with cover, title, author, and relevant status/metadata. Avoid overcrowding.
- Provide a book details panel/page with metadata, file location/category, tags, collections, reading status/progress, notes, and available actions.
- Provide contextual actions: open file, reveal in file manager, edit metadata, change cover, add to collection, add tag, move, copy, cut, paste, and remove from library.
- “Remove from library” must not be confused with deleting the underlying file. Make the distinction explicit.
- Support keyboard shortcuts for common actions, keyboard navigation, and drag-and-drop with a non-drag alternative.
- Use confirmation dialogs for destructive or potentially data-losing actions.
- Include loading, empty, error, and success states. Use skeletons or placeholders where appropriate.
- Keep visual hierarchy, spacing, typography, iconography, and interaction behavior consistent.
- Use the CUI capabilities documented in the local `CLAUDE.md`; do not assume unsupported widgets.
- Ensure layouts adapt to window resizing and different display scaling where CUI/platform support permits.
- Add accessible labels, focus handling, and clear interaction feedback where supported by CUI.

## 7. Localization and RTL preparation

- Build and validate the first complete UI in English.
- Keep user-facing strings centralized rather than scattering hard-coded text through UI code.
- Avoid embedding English labels into database keys or business logic.
- Use stable internal enum values/identifiers and translate only their presentation.
- Avoid layout assumptions that make later RTL support difficult; prefer logical leading/trailing alignment concepts where the UI framework supports them.
- Arabic localization, RTL layout, font selection, and text-shaping verification are deferred until the dedicated localization task. Do not partially ship an untested Arabic UI.
- The app's displayed brand name remains `مكتبتي` even in the English-first development phase.

## 8. Attribution, copyright, and open-source readiness

- Show a discreet About / Credits area stating **“Made by Anes Diaf”**.
- Show a dynamic copyright year based on the current system date, not a hard-coded year. Example presentation: `© {current year} Anes Diaf`.
- Keep the copyright year correct across New Year without requiring an app update.
- Do not claim a license has been selected until the user chooses one. Ask before adding a repository license if it is not already present.
- Include third-party dependency notices and comply with all dependency licenses.
- Do not add telemetry, analytics, advertising, accounts, or network-dependent features without explicit approval.
- Document the build, supported platforms, dependencies, data locations, and backup behavior.

## 9. Reliability, security, and data protection

- Treat document files, filenames, metadata, and cover images as untrusted input.
- Avoid executing macros, scripts, embedded content, or active document features.
- Use safe temporary files and atomic replacement where possible.
- Keep file operations recoverable and report partial failures.
- Avoid path traversal and validate all paths against the configured library root where required.
- Do not silently overwrite user files.
- Keep database writes transactional and validate referential integrity.
- Add tests for failure cases, not only happy paths.
- Ensure the app can recover from an interrupted scan or failed move without losing the user's original document.
- Do not send document content, filenames, or library metadata over the network.

## 10. Testing and quality gates

For each task, add or update tests appropriate to its scope.

At minimum, plan for:
- unit tests for domain logic, metadata normalization, filters, and reading progress;
- database tests for migrations, repositories, constraints, and transactions;
- filesystem tests using temporary directories for scan/import/move/copy/collision/missing-file behavior;
- search tests for ranking, combined filters, Unicode, and special characters;
- malformed/corrupt document tests and graceful error handling;
- regression tests for previously fixed issues;
- performance tests using a synthetic library of at least 8,000 books.

Before reporting a task complete:
- configure/build the relevant target;
- run relevant tests;
- check compiler warnings and fix newly introduced warnings where reasonable;
- manually verify the user-visible behavior when feasible;
- state exactly what was and was not tested.

Do not hide failed tests or describe an unbuilt change as working.

## 11. Documentation and delivery

Keep documentation current as implementation evolves. Add or update:
- `README.md` — project overview, build/run instructions, supported formats/platforms, and screenshots when available;
- `TASKS.md` — task status and acceptance criteria;
- architecture notes when a decision has lasting impact;
- dependency/license notices;
- user-facing data and backup guidance.

Do not mark a task complete merely because code was written. Mark it complete only when its acceptance criteria are met and the user has reviewed the result.

## 12. Scope discipline and decision-making

- Do not add an in-app PDF/EPUB reader, cloud sync, accounts, AI features, recommendations, OCR, or mobile application unless the user approves a dedicated task.
- Do not make irreversible choices about file ownership, metadata write-back, database location, or licensing without explaining trade-offs and getting approval where appropriate.
- When requirements are ambiguous, identify the smallest safe assumption and ask one focused question if the decision blocks implementation.
- Prefer a working, maintainable, tested feature over speculative abstraction.
- Preserve existing working behavior unless the current task explicitly changes it.
