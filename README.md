# Maktabati (مكتبتي)

A local-first desktop application for discovering, cataloguing, organizing, searching, and tracking a personal digital book library.

## Supported formats
- PDF
- DOC
- DOCX
- EPUB

## Build
Requirements:
- CMake 3.14+
- A C compiler (MSVC/MinGW on Windows)
- Internet access on first configure to fetch dependencies

Steps:
1. Configure: `cmake -S . -B build`
2. Build: `cmake --build build --target maktabati`
3. Run: `build/Debug/maktabati.exe` (Windows)

## Category page grouping
The category page offers a "Group by" control with these options:
- None: flat list or grid.
- Sub-category: group books by their direct sub-category.
- Collection: group books by collection; a book in several collections appears in each.

The selected grouping is saved in the settings table and restored on startup.

## Documentation
- [TASKS.md](TASKS.md) — task list and status.
- [docs/architecture.md](docs/architecture.md) — architecture notes.
- [docs/LOCALIZATION.md](docs/LOCALIZATION.md) — localization notes.
- [docs/FONTS.md](docs/FONTS.md) — UI font selection notes.

## Data location
The database, covers, and settings are stored in the OS app-data directory. The user's original documents are never modified unless explicitly requested.

## License
This project is licensed under the MIT + No Capture License (MITNC-1.1). See `LICENSE`.