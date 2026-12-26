# Localization

Maktabati keeps all user-facing text in one place.

## Files

- `src/ui/strings.h` defines the language enum and string IDs.
- `src/ui/strings.c` stores the English and Arabic text tables.
- `src/ui/shell.c` chooses the active language from settings and calls `mkt_strings_set_language`.

## Languages

- `MKT_LANG_EN` is the complete UI language.
- `MKT_LANG_AR` is a partial translation. Missing Arabic entries fall back to English.

The active language is read from the `ui_language` setting (`MKT_SETTINGS_KEY_UI_LANGUAGE`). `mkt_shell_state.ui_language` is `0` for English and `1` for Arabic. `mkt_shell_render` calls `mkt_strings_set_language` on every frame.

## String IDs

- Each user-facing string has an ID in the `mkt_string_id` enum.
- IDs start with `MKT_S_`.
- Internal IDs, database keys, and file names must stay language-independent.
- UI code must use `mkt_tr(MKT_S_...)` instead of hard-coded text.

## Adding a String

1. Add the ID to `src/ui/strings.h`.
2. Add the English text in `src/ui/strings.c` (`g_strings_en`).
3. Add the Arabic text in `src/ui/strings.c` (`g_strings_ar`) when available.
4. Use the ID in UI code.

## RTL and Arabic Text

- Arabic localization and RTL layout are a later task.
- `CUI_TEXT_SHAPING` is enabled in CMake for Arabic-script text.
- Do not ship partial or untested Arabic UI changes.
- The app name `مكتبتي` stays the same in all languages.

## Current Status

- English: complete.
- Arabic: partial translations exist for navigation, settings, and some pages.
- RTL layout: not implemented.

## Testing

- Run the UI tests after changing strings.
- Check that missing Arabic entries fall back to English.
- Keep string tables in sync with the enum order.
