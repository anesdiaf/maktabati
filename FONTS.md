# FONTS.md — Maktabati UI fonts (download on demand)

This file defines the architecture for UI font selection in Maktabati.
The user picks one font for English and one for Arabic in
**Settings → Appearance**. Fonts are not bundled. The app downloads a chosen
font from Google Fonts, caches it in app data, and uses it on the next render.
If the download fails or the app is offline, the app falls back to system fonts.

## Goals

- Keep build size small: no font files are committed.
- Stay local-first: the app works offline after a font is cached.
- Never block startup: a missing or failed font falls back to system fonts.
- Persist the user's choice across restarts.
- Keep English and Arabic font choices independent.

## Architecture

### 1. Catalog (static)

A curated list of offered families, split by language and style. Each entry
holds:

- Family name (shown in the UI).
- Language: English or Arabic.
- Style group: sans-serif or serif.
- Variable or static.
- Google Fonts specimen link.
- A download key used to resolve the font file URL.

The catalog lives in a small module (for example `src/ui/font_catalog.c`) or a
manifest file. No font bytes are stored here.

### 2. Download (network, on demand)

- A small platform HTTP download helper fetches the font file.
- Download happens only when the user selects a family not yet cached.
- The helper writes to a temp file, validates the result (non-empty, readable as
  a font), then moves it into the cache. A font is marked selected only after
  success.
- Show progress and a retryable error in the UI.

Network access requires explicit user approval per project rules. If approval is
not given, the feature is disabled and system fonts are used.

### 3. Cache (app data)

- Location: `<app data>/fonts/<family>/` (for example
  `%LOCALAPPDATA%\Maktabati\fonts\Inter\` on Windows).
- One or more `.ttf` files per family.
- The cache is the source of truth at runtime. The catalog only describes what
  can be offered.
- A corrupted or missing cached file triggers a re-download or fallback.

### 4. Settings (persistence)

- Keys: `font_en` and `font_ar`.
- Value: the selected family name (or empty for "default / system").
- Stored through the existing settings repository (`repo_settings`).
- Restored at startup.

### 5. Application (rendering)

- At startup, read `font_en` and `font_ar`.
- Load each cached file with `cui_font_load_file`.
- Assign it with `cui_font_set_role` for `CUI_FONT_BODY`, `CUI_FONT_MEDIUM`,
  and `CUI_FONT_DISPLAY`.
- Keep the other language's font as a fallback (`cui_font_add_fallback`) so
  mixed text renders.
- Apply changes immediately when the user picks a new font.
- If a cached file is missing or fails to load, fall back to `mkt_ui_init_fonts`
  (system font with Arabic glyphs) and log a warning. Never block startup.

### 6. Fallback (system fonts)

- Reuse the existing `mkt_ui_init_fonts` logic: try Segoe UI, Arial, then
  Tahoma on Windows.
- Used when no font is selected, the cache is empty, or a download fails.
- The Arabic brand text keeps rendering even without a downloaded font.

### 7. Offline behavior

- After a font is cached, no network is needed.
- On a fresh install or after clearing the cache, selections that point to
  missing files fall back to system fonts and show a retryable download error.

### 8. Licenses

- All offered families are from Google Fonts, mostly under SIL Open Font
  License 1.1 (OFL).
- Google Sans is OFL 1.1 but "Google" and "Google Sans" are trademarks of
  Google LLC. Include the upstream trademark notice.
- Document source and license in `third_party/NOTICE.md`. Do not claim a
  license for Maktabati itself.

## Font catalog

### English — sans-serif (variable)

| Family | Files (cached) | Google Fonts |
|---|---|---|
| Figtree | `Figtree-VariableFont_wght.ttf` (+ italic) | https://fonts.google.com/specimen/Figtree |
| Geist | `Geist-VariableFont_wght.ttf` | https://fonts.google.com/specimen/Geist |
| IBM Plex Sans | `IBMPlexSans-VariableFont_wdth,wght.ttf` | https://fonts.google.com/specimen/IBM+Plex+Sans |
| Inter | `Inter-VariableFont_opsz,wght.ttf` | https://fonts.google.com/specimen/Inter |
| Montserrat | `Montserrat-VariableFont_wght.ttf` | https://fonts.google.com/specimen/Montserrat |
| Noto Sans | `NotoSans-VariableFont_wdth,wght.ttf` | https://fonts.google.com/specimen/Noto+Sans |
| Quicksand | `Quicksand-VariableFont_wght.ttf` | https://fonts.google.com/specimen/Quicksand |
| Roboto | `Roboto-VariableFont_wdth,wght.ttf` | https://fonts.google.com/specimen/Roboto |
| Roboto Mono | `RobotoMono-VariableFont_wght.ttf` | https://fonts.google.com/specimen/Roboto+Mono |

### English — sans-serif (static)

| Family | Cache directory | Google Fonts |
|---|---|---|
| Fira Sans | `Fira_Sans/` (18 files) | https://fonts.google.com/specimen/Fira+Sans |
| Lato | `Lato/` (10 files) | https://fonts.google.com/specimen/Lato |
| Poppins | `Poppins/` (18 files) | https://fonts.google.com/specimen/Poppins |

### English — serif (variable)

| Family | Files (cached) | Google Fonts |
|---|---|---|
| Playfair Display | `PlayfairDisplay-VariableFont_wght.ttf` | https://fonts.google.com/specimen/Playfair+Display |
| Yrsa | `Yrsa-VariableFont_wght.ttf` | https://fonts.google.com/specimen/Yrsa |

### English — serif (static)

| Family | Cache directory / files | Google Fonts |
|---|---|---|
| Crimson Text | `CrimsonText-*.ttf` (6 files) | https://fonts.google.com/specimen/Crimson+Text |
| Cutive Mono | `CutiveMono-Regular.ttf` | https://fonts.google.com/specimen/Cutive+Mono |
| DM Serif Display | `DMSerifDisplay-*.ttf` (2 files) | https://fonts.google.com/specimen/DM+Serif+Display |
| Fauna One | `FaunaOne-Regular.ttf` | https://fonts.google.com/specimen/Fauna+One |
| Pridi | `Pridi-*.ttf` (6 files) | https://fonts.google.com/specimen/Pridi |
| Scope One | `ScopeOne-Regular.ttf` | https://fonts.google.com/specimen/Scope+One |

### Arabic — variable

| Family | Files (cached) | Google Fonts |
|---|---|---|
| Baloo Bhaijaan 2 | `BalooBhaijaan2-VariableFont_wght.ttf` | https://fonts.google.com/specimen/Baloo+Bhaijaan+2 |
| Google Sans | `GoogleSans-VariableFont_GRAD,opsz,wght.ttf` | https://fonts.google.com/specimen/Google+Sans |
| Handjet | `Handjet-VariableFont_ELGR,ELSH,wght.ttf` | https://fonts.google.com/specimen/Handjet |
| Noto Sans Arabic | `NotoSansArabic-VariableFont_wdth,wght.ttf` | https://fonts.google.com/specimen/Noto+Sans+Arabic |
| Reem Kufi Fun | `ReemKufiFun-VariableFont_wght.ttf` | https://fonts.google.com/specimen/Reem+Kufi+Fun |
| Vazirmatn | `Vazirmatn-VariableFont_wght.ttf` | https://fonts.google.com/specimen/Vazirmatn |

### Arabic — static

| Family | Cache directory / files | Google Fonts |
|---|---|---|
| Amiri | `Amiri/` (4 files) | https://fonts.google.com/specimen/Amiri |
| Harmattan | `Harmattan/` (4 files) | https://fonts.google.com/specimen/Harmattan |
| Lateef | `Lateef/` (7 files) | https://fonts.google.com/specimen/Lateef |
| Qahiri | `Qahiri-Regular.ttf` | https://fonts.google.com/specimen/Qahiri |

## Open decisions

- Curate the offered families (all listed, or a smaller subset).
- Should font choice affect generated covers?
- Direct download URL strategy (CSS API vs pinned URLs).
- Allow user-supplied local font files in addition to downloads.

## Related task

See TASKS.md: T38 (UI font selection, English and Arabic, download on demand).
