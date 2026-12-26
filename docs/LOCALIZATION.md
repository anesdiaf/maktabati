# Localization

Maktabati uses centralized string IDs.

Rules:
- All user-facing text must be added to `src/ui/strings.h` and `src/ui/strings.c`.
- UI code must use `mkt_tr(MKT_S_...)` instead of hard-coded text.
- Internal IDs and database keys must stay stable and language-independent.
- English is the first complete UI language.
- Arabic and RTL are a separate later task.
- Do not ship partial translations.