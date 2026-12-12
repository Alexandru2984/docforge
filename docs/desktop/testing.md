# Testing

## Automated suites

```sh
ctest --test-dir build/dev --output-on-failure
```

| Suite | Covers |
| --- | --- |
| `tst_pageselection` | Page ranges, `z`, duplicates, limits, rotation normalization |
| `tst_pageplan` | Ordered plans, blanks, crop margins, rotation, serialization |
| `tst_viewlayout` | Rotation-aware sizes, page stacking, centering, fit modes, zoom clamp |
| `tst_storage` | Schema migration to v2, recent files, library items, drafts, job history |
| `tst_capabilities` | Tool discovery, availability, version probing |
| `tst_processrunner` | Process success, timeout, cancellation, output bound, environment |
| `tst_processing` | Native qpdf operations with independent output validation |
| `tst_pdfview` | Rendered page pixels, selection, navigation, zoom, rotation |
| `tst_pdftab` | Document open, async search, thumbnails, metadata |
| `tst_mainwindow` | Home/library tabs, document tabs, search, zoom, language, theme |
| `tst_editor` | Object JSON, rotation hit testing, groups, z-order, align, undo, drafts |
| `tst_editorexport` | Overlay export geometry, Unicode overlays, genuine text replacement, organizer, annotations |
| `tst_editorui` | Overlay creation/move, undo via UI, in-place native text, editor mode, draft autosave, library rows, organizer draft load, icons |
| `tst_newdocument` | Flowing rich-text export, Romanian text, pagination, empty document |

All fourteen suites pass locally and in Desktop CI (run 49034538180, Qt 6.8.3).
Helper-backed suites skip cleanly when the project `.venv` is unavailable.

## Independent output verification

`tst_processing` and `tst_editorexport` do not trust the processor's success
flag:

- qpdf C++ readers check page counts, page sizes and annotation dictionaries;
- `qpdf --check` validates structure;
- `pdftotext` and `QPdfDocument::getAllText` independently confirm page order,
  original text, replacement text and absence of the replaced text;
- `QPdfDocument::render` rasterizes exported pages at 72 DPI to verify overlay
  positions on simple, rotated and cropped pages;
- source SHA-256 hashes are compared before/after each suite.

Examples of verified behavior:

- a red overlay at oriented `(60,60,120,40)` lands at that location on export;
- rotated pages keep the overlay in displayed coordinates;
- cropped pages with a non-zero MediaBox keep the overlay inside the CropBox;
- Romanian overlay text (`ăâîșț`) is present in the exported text layer;
- native replacement makes the new text extractable and the old text absent,
  while other pages and lines remain unchanged;
- unsupported Unicode replacement in a WinAnsi Helvetica run fails explicitly;
- organizer output preserves page order, page sizes, rotation and blank pages;
- annotations are appended without removing an existing square annotation or
  the page content.

## Fixtures

`desktop/tests/fixtures/generate.py` produces synthetic PDFs with mixed page
sizes, CropBox offsets, non-zero MediaBox origins and 90/180/270 rotations. No
confidential documents are used.

## Graphical verification

The application was launched in an isolated profile with a synthetic document
and its window was captured directly (no global input, no full-screen capture).
Dark editor mode and light home mode were inspected for layout, icon contrast,
Romanian text and panel clipping. UI interaction paths are covered by Qt Test;
manual desktop automation is prohibited by `AGENTS.md`.

Manual checklist:

1. Open a PDF; confirm thumbnails, outline and tabs.
2. Enable Edit PDF; add text/shapes/images; move, resize and rotate.
3. Use layers to lock/hide and reorder objects; undo/redo.
4. Export an edited PDF and compare it with the preview.
5. Enable Edit text and replace a supported run; export and verify extraction.
6. Open the organizer, add multiple sources, reorder, crop, insert a blank page,
   save a draft and export.
7. Add a native annotation and inspect it in an external PDF reader.
8. Import a library copy, add tags/collection and remove the reference without
   deleting the original.
9. Create a new flowing document, export and reopen it.
