# Implementation report

Updated: 2026-12-13

Version: 0.3.0 (Milestone C)

## Environment

- Ubuntu (GNOME, Wayland) x86-64
- Qt 6.10.2 locally; CI Qt 6.8.3
- qpdf 12.3.2 with `qpdf::libqpdf`
- Poppler 26.01, Ghostscript 10.06, LibreOffice 26.2, Tesseract 5.5, Java 17
- GCC 15.2, CMake 4.2.3, Ninja
- Project helper runtime: pikepdf 10.18.4, ReportLab 5.1.3 in `desktop/.venv`
- Missing: ocrmypdf, veraPDF, img2pdf

Executable: `/home/micu/Projects/docforge-desktop/desktop/build/dev/docforge-desktop`

## Implemented in this milestone

### Visual workspace

- Replaced the ad-hoc palette with `ThemeTokens` for window/surface/panel/border/
  text/accent/danger/warning/success/canvas/selection and generated a new
  light/dark stylesheet with modern tabs, toolbars, docks, inputs, tables,
  menus, scrollbars and status bar.
- Added 59 original SVG icons with a theme-aware renderer (16/20/24/32 px and
  2× pixmaps).
- Main window: compact command bar (Home, Edit, Organize, Convert, Review,
  Tools), document toolbar shown in edit mode, document tabs with dirty marker
  and custom close button, outline/thumbnail panels, properties and layers
  docks, compact status bar.
- Home workspace: document actions, organizer/library/drafts entry points,
  recent documents table and empty state.
- Library tab with search, filter, collection, sort and table actions.

### Overlay editor

- `EditorObject`/`EditorDocument` model with stable page coordinates, typography,
  colors, paths, images, groups, locks, visibility, z-order, alignment,
  distribution, clipboard, snapshot undo/redo and JSON drafts.
- `EditorOverlay`: page-accurate painting, selection handles, move, resize,
  rotate, marquee selection, shape/text/ink creation, inline native-text editor.
- `EditorInspector`: text, typography, alignment, geometry, appearance, opacity,
  auto-height and overflow warning.
- `EditorLayers`: page object list with visibility, lock, group, ordering and
  delete.
- Export helper generates a vector overlay PDF with ReportLab (embedded TTF,
  Unicode) and places it with pikepdf using CropBox coordinates and page
  rotation; original page content is preserved. Text runs are provided as
  precomputed lines for deterministic placement.

### Native PDF text replacement

- Content-stream parser detects simple text runs, fonts, encodings, sizes,
  oriented rectangles and editability.
- Replacement rewrites the Tj/TJ string operand and rebuilds the content stream;
  it does not cover original text with a rectangle.
- In-place editor over the detected rectangle; replacements are stored in the
  draft and exported with the document.
- Unsupported characters, fonts, multi-run blocks and rotated runs are rejected
  with explicit reasons.

### Organizer, library, drafts

- Multi-source page organizer with incremental thumbnails, drag reorder,
  selection, rotation, duplication, removal, reverse, blank insertion, crop,
  undo/redo, background preview and export.
- SQLite migration to v2 with `library_items`, `library_collections` and
  `drafts`; managed copies remain inside the app data directory and references
  never delete originals.
- Editor draft autosave (1.2 s debounce), recovery question on open, source
  mtime/size warning, save-before-close option, rename/duplicate/delete dialog.
  Organizer drafts save/load their page plan through the same drafts catalog.

### Annotations and new documents

- Append-only native annotations: square, text note, highlight, underline and
  line with color/opacity/contents; existing annotations and widgets remain.
- `NewDocumentDialog` uses `QTextDocument` for rich text, images, tables, page
  size/orientation/margins and automatic pagination, exported with `QPdfWriter`.
- An explicit approximate reconstruction action extracts PDF text into this
  flowing editor with a fidelity warning; the source PDF is untouched.
- Overlay text includes auto-height, a fixed-height overflow warning and an
  explicit "Fit text" shrink action.
- Workspace layout reset clears only DocForge window/panel preferences.

## Defects found and fixed

- pikepdf `Page.rotate` is a method, not a settable property; rotation is written
  through the page object.
- Extracting only the requested helper script broke sibling imports; all helper
  scripts are now extracted into a versioned cache directory.
- `python -I` prevented sibling module imports; helpers run with `-B` and
  isolated environment instead.
- SQLite rejected null bindings for `managed_path` and duplicate draft source;
  empty non-null strings are used.
- Library tab addition changed non-closable tab and document-index handling;
  close guards and tests were updated.
- Properties inspector clipped controls; minimum dock width and layout were
  corrected.
- Search/selection and thumbnail regressions from 0.2.0 remain covered by tests.
- Header/toolbar close button used the platform red icon; a themed SVG close
  button is installed per document tab.

## Verification

- Local build: success.
- `ctest --test-dir build/dev --output-on-failure`: 14/14 suites pass before
  the acceptance expansion. The mandatory helper-enabled acceptance run now
  executes 157 cases in 20 suites with 0 failed and 0 skipped.
- Helper-backed tests validate exported PDFs with qpdf C++ readers,
  `qpdf --check`, `pdftotext`, `QPdfDocument::getAllText` and 72-DPI
  `QPdfDocument::render`; source hashes are unchanged.
- Verified overlay placement on simple, 90°-rotated and CropBox/MediaBox-offset
  pages; Unicode overlay text extraction; genuine native replacement with old
  text absent and other pages intact; organizer page order/sizes/crop/blank;
  annotation preservation and creation.
- Graphical verification: isolated dark editor and light home windows were
  captured window-only; Romanian menu/dialog text and diacritics render.
- Desktop CI: run 49036267794, Qt 6.8.3, helper venv installed; 14/14 suites
  passed (100%).
- Milestone commits: `3b0a2e4` implementation, `c8a2b49` documentation,
  `5a14537` CI include fix, `3202523` organizer drafts/workspace refinements,
  `59b8570` deterministic rendered-image test, `c462519` organizer draft load
  test.

## Acceptance coverage expansion

Added application-scoped acceptance suites without duplicating the existing
model tests:

- `tst_editorworkflow`: full MainWindow editor workflow with real overlay
  handles, inspector edits, grouping/alignment/layers/locks, undo/redo, image
  insertion, editor export through the application, output rasterization,
  reopening, and editor draft recovery with objects, formatting and groups.
- `tst_nativeworkflow`: detect-inline-edit-undo-redo-autosave-recover-export
  workflow, independent new/old text checks, unsupported Unicode rejection and
  unsupported-font read-only behavior.
- `tst_geometryworkflow`: page-coordinate invariance across zoom and viewport
  changes plus UI placement exported and raster-verified on rotated, cropped and
  300×300 mixed pages.
- `tst_organizerworkflow`: the full organizer UI operation set, draft save/load,
  background export and independent page order/size/content verification.
- `tst_libraryworkflow`: managed copy and reference semantics, tags, collection,
  favorites, search/filter, opening through the app, missing detection,
  persistence, removal safety and source-change detection.
- `tst_annotationworkflow`: dialog-driven annotation submission and qpdf
  verification that an existing widget/AcroForm field survives.
- `tst_newdocument`: image, table, A5 landscape page setup, margins, Romanian
  text, pagination and reopen verification.

Testability seams added without changing the architecture: MainWindow export and
image-insertion entry points, library item operations, organizer plan/draft
operations, annotation plan/submission, flowing-document image/table insertion,
and draft-source comparison.

### Defects found and fixed by the new coverage

- Selection handles were computed in page coordinates but hit-tested/drawn in
  viewport coordinates. Handles now use mapped viewport points; resize and
  rotation are covered by the full editor workflow.
- Organizer draft JSON used `rotation` while the export helper expected
  `rotate`, and blank pages lost their custom size. The schema is now round-trip
  consistent and the helper accepts the stored schema.
- Organizer export connected a lambda with `Qt::UniqueConnection`, which asserts
  on the supported Qt versions. The connection is now registered normally.
- Draft lookup with an empty organizer source failed because a null QString was
  bound to SQL; null/empty values are normalized. Organizer draft recovery is
  now covered.
- Recovering a draft no longer re-triggers the open-document recovery prompt.

### Mandatory dependency policy

`DOCFORGE_REQUIRE_HELPERS=1` is set in Desktop CI. Helper-dependent acceptance
tests fail instead of skipping there; the full run reports zero skips. A
minimal developer run may skip helper suites only without that variable.

## Not verified

- Windows and macOS builds.
- OCR, PDF/A, Office conversion.
- Direct editing of existing annotations.
- Exact reconstruction of arbitrary PDF layouts (the available reconstruction is
  explicitly approximate).
- Subjective visual design, platform-specific Windows/macOS behavior and
  third-party reader appearance remain manual.
- Distribution/licensing.
