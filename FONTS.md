# Fonts

Maktabati lets the user pick a UI font separately for English and Arabic.

## Selection

Settings -> Language/Fonts section provides two selectors:

- English font
- Arabic font

Each selector lists curated Google Fonts for that language. The first entry is
"System default", which restores the built-in font (Inter for English).

## Download and cache

A font is downloaded only when the user selects it. The file is saved to:

`<app data>/fonts/<family>/<filename>`

The selection is persisted (`font_en`, `font_ar` settings keys) only after a
successful download. If the download fails or the app is offline, the previous
selection stays and a warning is logged.

## Rendering

Cached files are loaded with `cui_font_load_file` and applied to
`CUI_FONT_BODY`, `CUI_FONT_MEDIUM`, and `CUI_FONT_DISPLAY`. The other
language's font is kept as a fallback so mixed text renders correctly.

## Fallback

When a cached file is missing or fails to load, the app falls back to the
existing system-font logic (`mkt_ui_init_fonts`) and logs a warning. The app
keeps working offline.

## Licensing

All curated fonts are from Google Fonts, licensed under the SIL Open Font
License 1.1. See `third_party/NOTICE.md`.
