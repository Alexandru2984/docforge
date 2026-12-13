# Testing

## Automated suites

```sh
ctest --test-dir build/dev --output-on-failure
```

Mandatory full-capability run:

```sh
DOCFORGE_REQUIRE_HELPERS=1 ctest --test-dir build/dev --output-on-failure
```

20 CTest executables · **169 executed test cases** · **169 passed** · **0 failed**
· **0 skipped** in the mandatory helper-enabled run. Final Desktop CI for 0.4
is recorded in the implementation report after the milestone push.

| Suite | Level | Covers |
| --- | --- | --- |
| `tst_pageselection` | model | Page ranges, `z`, duplicates, limits, rotation normalization |
| `tst_pageplan` | model | Ordered plans, blanks, crop margins, rotation, serialization |
| `tst_viewlayout` | model | Rotation-aware sizes, stacking, centering, fit modes, zoom clamp |
| `tst_storage` | persistence | Schema v2, recent files, library items, drafts, job history |
| `tst_capabilities` | model | Tool discovery and version probing |
| `tst_processrunner` | process | Success, timeout, cancellation, output bound, environment |
| `tst_processing` | integration | Native qpdf operations with independent validation |
| `tst_pdfview` | widget | Rendered page image, selection, navigation, zoom, rotation |
| `tst_pdftab` | widget | Open, async search, thumbnails, metadata |
| `tst_mainwindow` | widget | Home/library tabs, document tabs, search, zoom, language, theme |
| `tst_editor` | model | Object JSON, hit testing, groups, z-order, align, undo, drafts |
| `tst_editorexport` | integration/output | Overlay geometry, Unicode, native simple/multi-run/rotated/composite replacement, organizer engine, annotations |
| `tst_editorui` | widget | Overlay creation/move, undo, inline text, editor mode, draft autosave, library rows, organizer draft load |
| `tst_editorworkflow` | end-to-end | Full editor: shapes/text/image, handles, grouping, alignment, layers, lock/visibility, formatting, overflow, collisions, paragraph layout, undo, export via MainWindow, reopen, draft recovery |
| `tst_nativeworkflow` | end-to-end | Detect, inline edit, undo/redo, autosave, recover in a new window, export, extract, unsupported Unicode/font |
| `tst_geometryworkflow` | end-to-end | Zorder/resize invariance across zoom/viewport; UI placement exported on rotated, cropped and mixed pages |
| `tst_organizerworkflow` | end-to-end | Multi-source add, select, rotate, duplicate, remove, crop, blank, move, undo/redo, draft save/load, export and independent page verification |
| `tst_libraryworkflow` | end-to-end | Reference, managed import, tags, collection, favorite, search, filter, open via app, remove, missing, persistence, source-change detection |
| `tst_annotationworkflow` | end-to-end/output | Annotation creation, existing annotation edit/delete through the manager, qpdf annotation and AcroForm/widget preservation |
| `tst_newdocument` | end-to-end/output | Romanian text, image, table, page setup, pagination, headers/footers/page numbers, explicit page breaks, first-page suppression, flow drafts, reopen |

See `coverage-matrix.md` for the mapping from each manual checklist item to
automated assertions.

## Independent output verification

Tests do not trust the processor's success flag:

- qpdf C++ readers check page counts, page sizes, page rotation, annotation
  dictionaries and AcroForm fields;
- `qpdf --check` validates structure;
- `pdftotext` and `QPdfDocument::getAllText` confirm page order, original text,
  replacement text and absence of replaced text;
- `QPdfDocument::render` rasterizes exported pages to verify overlay and image
  positions on simple, rotated, cropped and tiny pages;
- source SHA-256 hashes are compared before and after each suite.

Verified examples: UI-created overlays remain at the same page coordinates
after zooming/resizing and export to the expected pixels; native replacement
removes the old text; organizer output keeps order/size/rotation/text; form
widgets survive annotation creation; image pixels and A5 landscape dimensions
appear in flowing-document exports.

## Mandatory vs minimal runs

`DOCFORGE_REQUIRE_HELPERS=1` turns missing helper dependencies into failures in
mandatory editor, native-text, geometry, organizer and annotation suites.
Desktop CI sets it and provisions `desktop/.venv` with pikepdf and reportlab. A
developer run without that variable may skip helper suites, but is not counted
as full-capability verification. Skipped scenarios are never treated as passed.

## Fixtures

`desktop/tests/fixtures/generate.py` produces synthetic PDFs with mixed page
sizes, CropBox offsets, non-zero MediaBox origins, 90/180/270 rotations, an
unsupported-font text page and an AcroForm widget fixture. No confidential
documents are used.

## Graphical verification

Application-scoped offscreen Qt Test covers ordinary functional interaction.
The application was also launched in an isolated profile for window-only visual
inspection; no global input or full-screen capture is used. Manual desktop
automation is prohibited by `AGENTS.md`.

Manual inspection is now limited to:

- subjective visual design/theme quality;
- annotation/overlay appearance in third-party readers;
- Windows/macOS behavior not built here;
- approximate reconstruction fidelity on arbitrary complex PDFs;
- features explicitly listed as not implemented.
