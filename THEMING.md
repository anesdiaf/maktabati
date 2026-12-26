# Task: Add Comfortable Reader Color Palettes to Maktabati

## Objective

Implement a dedicated **Reader Appearance** system in Maktabati, providing six carefully designed reading palettes: three light and three dark.

The palettes must be independent of the application's existing Light and Dark themes. Changing the reader palette must never change the application's overall UI theme.

The most important requirement is to introduce a distinct **Paper Background** color, visually separating the reading surface from the surrounding reader background.

## 1. Before implementation

1. Read `AGENTS.md` and `TASKS.md`.
2. Read `build_deps/cui-src/CLAUDE.md` before modifying any CUI code.
3. Inspect the existing application architecture, theme implementation, settings system, persistence layer, and CUI styling capabilities.
4. Identify how the application currently handles colors, styles, settings, and theme switching.
5. Reuse existing infrastructure wherever possible.
6. Do not assume CUI supports APIs that have not been verified in its source or documentation.

Do not rebuild the application from scratch or introduce an unrelated UI architecture.

## 2. Implement the six palettes

All colors must be centralized in a reusable palette definition rather than scattered throughout the reader implementation.

### Light palettes

**A. Warm Ivory — Default Light Reader Palette**

| Color token | Hex |
|---|---|
| Reader background | `#EAE3D6` |
| Paper background | `#F6F1E7` |
| Primary text | `#302E29` |
| Secondary text | `#777064` |
| Accent | `#98734C` |

Description: Warm, traditional paper appearance suitable for novels, long-form reading, and general use.

**B. Soft Sage**

| Color token | Hex |
|---|---|
| Reader background | `#E3E9DF` |
| Paper background | `#F0F3EA` |
| Primary text | `#2D382F` |
| Secondary text | `#718071` |
| Accent | `#66836A` |

Description: Muted natural green undertones with a gentle appearance.

**C. Mist Blue**

| Color token | Hex |
|---|---|
| Reader background | `#E1E9EF` |
| Paper background | `#F0F4F7` |
| Primary text | `#293744` |
| Secondary text | `#728493` |
| Accent | `#577C9B` |

Description: Subdued blue-gray appearance suitable for technical reading and study.

### Dark palettes

**D. Warm Charcoal — Default Dark Reader Palette**

| Color token | Hex |
|---|---|
| Reader background | `#1E1D1A` |
| Paper background | `#292722` |
| Primary text | `#EAE2D5` |
| Secondary text | `#A69D90` |
| Accent | `#D0A66C` |

Description: Warm dark gray with subtle brown undertones. Avoids the harsh appearance of pure black.

**E. Forest Night**

| Color token | Hex |
|---|---|
| Reader background | `#171F1A` |
| Paper background | `#222D25` |
| Primary text | `#E0E9DF` |
| Secondary text | `#9BAE9E` |
| Accent | `#91B79A` |

Description: Deep muted green with soft sage text.

**F. Midnight Blue**

| Color token | Hex |
|---|---|
| Reader background | `#171F2A` |
| Paper background | `#222D3B` |
| Primary text | `#E1EAF4` |
| Secondary text | `#9BAABD` |
| Accent | `#89AFCF` |

Description: Deep blue-gray with cool, subdued text.

## 3. Reader Appearance settings

Add a dedicated settings section:

`Settings → Appearance → Reader Appearance`

The section should contain:

### Palette selection

- Display all six palettes.
- Organize them into Light and Dark groups.
- Show palette names and color previews.
- Display the actual reader background, paper background, text, and accent colors in each preview.
- Clearly indicate the currently selected palette.
- Allow switching palettes without restarting the application.

### Reader preferences

Keep these settings independent of palette selection:

- Font family.
- Font size.
- Line spacing.
- Page width.
- Page margins.

Use the application's existing settings infrastructure if available. Do not implement unrelated reader features as part of this task.

## 4. Reader visual implementation

The reader should have two visually distinct surfaces:

1. **Reader background:** The surrounding area behind the document.
2. **Paper background:** The actual reading surface containing the text.

The paper must be visually distinguishable without relying on excessive borders, shadows, or decorative effects.

Apply palette colors consistently to:

- Paper background.
- Primary document text.
- Secondary text.
- Links and interactive text.
- Selection and highlighting.
- Reader controls and relevant icons.
- Page navigation and reading indicators.

Use restrained accent colors. Avoid overly saturated colors and excessive visual decoration.

Ensure that text remains readable and that selection and focus states remain visually distinguishable.

## 5. Persistence and independence

- Persist the selected reader palette.
- Persist font and layout preferences.
- Restore preferences when the application restarts.
- Default to Warm Ivory when no light palette preference exists.
- Default to Warm Charcoal when no dark palette preference exists.
- Preserve the user's existing application theme preference.
- Switching the application's Light/Dark theme must not unexpectedly overwrite reader preferences.
- Switching reader palettes must not affect application-wide colors.

If the existing settings architecture supports per-book overrides cleanly, prepare the design for future support, but do not introduce unnecessary complexity.

## 6. PDF and EPUB considerations

The reader palette must not silently modify original document files.

For PDFs:

- Apply the selected reader background to the surrounding viewer area.
- Do not recolor the actual PDF page by default.
- If PDF night-mode processing already exists, preserve it.
- Do not introduce PDF recoloring as part of this task.

For EPUB or other reflowable formats:

- Apply the paper background and text colors to the actual reading surface.
- Ensure that the selected font and spacing settings are respected.

If the current application does not yet have an integrated reader, implement only the reusable palette definitions and settings infrastructure needed by the existing architecture. Do not invent a new reader implementation.

## 7. Code quality and architecture

- Use C99 and the existing project conventions.
- Keep palette definitions centralized and reusable.
- Avoid duplicated color definitions.
- Use meaningful names for palette IDs and color tokens.
- Follow existing memory-management and error-handling conventions.
- Avoid unnecessary dependencies.
- Ensure that the implementation works with the project's existing CUI version.
- Keep the implementation modular and easy to extend with additional palettes later.

## 8. Testing and acceptance criteria

The task is complete when:

- All six palettes are available.
- All six palettes use their exact specified color values.
- Paper and reader backgrounds are separate.
- Palette previews accurately represent their colors.
- The selected palette applies immediately.
- Palette settings persist after restarting.
- Reader settings remain independent of the application theme.
- Existing application themes continue working.
- PDF documents are not modified.
- EPUB reading surfaces use the selected palette where supported.
- The project builds successfully without introducing regressions.

## 9. Workflow requirements

Work incrementally.

1. Inspect the existing implementation.
2. Present a brief implementation plan.
3. Implement the palette definitions and settings integration.
4. Integrate the palettes into the existing reader where available.
5. Build and test.
6. Report changed files, implementation details, and test results.

**IMPORTANT: Stop after completing this task and wait for my explicit approval before starting another task. Do not automatically proceed to other tasks in TASKS.md.**