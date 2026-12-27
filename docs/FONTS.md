# UI fonts (download on demand)

Maktabati lets the user choose one UI font for English and one for Arabic.
The choice is made in **Settings → Appearance**. Fonts are not bundled in the
build. The app downloads a chosen font from a pinned raw GitHub URL, caches it
in app data, and uses it on the next render. If the download fails or the app
is offline, the app falls back to system fonts.

## Goals

- Keep the build small: no font files are committed.
- Stay local-first: after a font is cached, no network is needed.
- Never block startup: a missing or failed font falls back to system fonts.
- Keep English and Arabic font choices independent.
- Persist the user's choice across restarts.

## Architecture

### 1. Catalog

The catalog is a static C array in `src/ui/font_catalog.c`. Each entry has:

- Family name (shown in the UI).
- Language: 0 for English, 1 for Arabic.
- Direct download URL (raw `github.com/google/fonts` file).
- Cached file name.

No font bytes are stored in the repository. The catalog only describes what can
be offered.

### 2. Download

- `src/platform/http_download.c` provides the platform HTTP download helper.
- A download starts only when the user selects a family that is not cached.
- The helper writes to a temp file, validates it (non-empty and readable as a
  font), then moves it into the cache.
- A font is marked selected only after a successful download.
- The UI shows download progress and a retryable error.

### 3. Cache

- Path: `<app data>/fonts/<family>/<filename>` (see `mkt_font_cache_path`).
- App data resolves to `%LOCALAPPDATA%\Maktabati` on Windows and
  `~/.local/share/maktabati` on macOS/Linux, or the `MAKTABATI_DATA_DIR`
  override.
- One file is cached per family.
- A corrupted or missing cached file triggers a re-download or fallback.

### 4. Settings

- Keys: `font_en` and `font_ar`.
- Value: the selected family name, or empty for "system default".
- Stored through `mkt_settings_set` and restored in `mkt_shell_state_init`.
- Restored at startup.

### 5. Rendering

- `mkt_ui_apply_fonts` loads each cached file with `cui_font_load_file`.
- It assigns the font with `cui_font_set_role` for `CUI_FONT_BODY`,
  `CUI_FONT_MEDIUM`, and `CUI_FONT_DISPLAY`.
- The other language's font is added as a fallback with
  `cui_font_add_fallback` so mixed text renders.
- Changes apply immediately when the user picks a new font.
- If a cached file is missing or fails to load, the app falls back to
  `mkt_ui_init_fonts` (system fonts with Arabic glyphs) and logs a warning.

### 6. Fallback (system fonts)

- Windows candidates: `segoeui.ttf`, `arial.ttf`, `tahoma.ttf`.
- Used when no font is selected, the cache is empty, or a download fails.
- The Arabic brand text keeps rendering without a downloaded font.

### 7. Offline behavior

- After a font is cached, no network is needed.
- On a fresh install or after clearing the cache, a selection that points to a
  missing file falls back to system fonts and shows a retryable download error.

## Font catalog

### English

Figtree, Geist, IBM Plex Sans, Inter, Montserrat, Noto Sans, Quicksand,
Roboto, Roboto Mono, Fira Sans, Lato, Poppins, Playfair Display, Yrsa,
Crimson Text, Cutive Mono, DM Serif Display, Fauna One, Pridi, Scope One.

### Arabic

Baloo Bhaijaan 2, Google Sans, Handjet, Noto Sans Arabic, Reem Kufi Fun,
Vazirmatn, Amiri, Harmattan, Lateef, Qahiri.

## Licenses

- All offered families come from Google Fonts, mostly under SIL Open Font
  License 1.1 (OFL).
- Google Sans is OFL 1.1, but "Google" and "Google Sans" are trademarks of
  Google LLC. The upstream trademark notice applies.
- Sources and licenses are listed in `third_party/NOTICE.md`.
- Maktabati does not claim a license of its own here.

## Related task

See TASKS.md: T38 (UI font selection, English and Arabic, download on demand).
