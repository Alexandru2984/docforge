# Implementation report

Updated: 2026-12-13

Current desktop version 0.6.2.

## 0.6.2 local reliability and security hardening

Profile ownership now covers database startup and shutdown. Managed imports
preserve their existing associations, permanent deletion confines eligible
files, and editor drafts flush before close. Jobs drain cancellation results
before closing SQLite. Backup and restore use application-owned staging and
isolated restoration relinks archived managed editor and organizer sources.
Linux helpers restrict ordinary IPv4 and IPv6 sockets. The redaction prompt
describes the scope of rasterization and separates sanitization. PDF metadata
editing now keeps encoded filenames alive for qpdf. See
[independent-review.md](independent-review.md) for regression evidence and
[performance.md](performance.md) for measurements.

## 0.6.1 independent stabilization

The independent review verified the Linux build and corrected defects in backup
and restore, managed file deletion, publication, workflow and batch handling,
native text positioning, redaction, rendering, process cancellation, drafts
and export. See [independent-review.md](independent-review.md) for reproducible
findings, acceptance results and remaining limitations. Earlier sections
below retain the evidence reported for their own milestones.


## 0.6.0 implementation environment

- Ubuntu (GNOME, Wayland) x86-64
- Qt 6.10.2 locally; CI Qt 6.8.3
- qpdf 12.3.2 with `qpdf::libqpdf`
- Poppler 26.01, Ghostscript 10.06, LibreOffice 26.2, Tesseract 5.5, Java 17
- GCC 15.2, CMake 4.2.3, Ninja
- Project helper runtime: pikepdf 10.18.4, ReportLab 5.1.3, OCRmyPDF 16.13.0,
  Pillow 13.0.0 in `desktop/.venv`
- veraPDF 1.30.4 in `desktop/.verapdf/1.30.4` (official
  `verapdf-greenfield-1.30.4-installer.zip`, SHA-256
  `04415ef3f149526a3048b9889723e81320ddf013bd891bcc7f0f297f3eadcc23`,
  signed key fingerprint `13DD102B4DD69354D12DE5A83184863278B17FE7`)
- Missing: img2pdf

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
- `ctest --test-dir build/dev --output-on-failure` mandatory helper-enabled
  0.4 run: 20/20 suites and 169/169 cases passed, 0 failed, 0 skipped. The 0.3
  acceptance baseline was 157 cases.
- Helper-backed tests validate exported PDFs with qpdf C++ readers,
  `qpdf --check`, `pdftotext`, `QPdfDocument::getAllText` and 72-DPI
  `QPdfDocument::render`; source hashes are unchanged.
- Verified overlay placement on simple, 90°-rotated and CropBox/MediaBox-offset
  pages; Unicode overlay text extraction; genuine native replacement with old
  text absent and other pages intact; organizer page order/sizes/crop/blank;
  annotation preservation and creation.
- Graphical verification: isolated dark editor and light home windows were
  captured window-only; Romanian menu/dialog text and diacritics render.

## 0.6.0 automation, local lifecycle and professional reliability

### Automation and execution

- `Workflow` model/catalog with validated ordered steps, each/combined modes,
  type propagation, first-step constraints, bounded step and operation budgets,
  built-in templates and JSON persistence in SQLite schema v3.
- `WorkflowExecutor` runs each step through the existing `Processor` staging,
  validation and publication path. Intermediates live in a task-owned
  temporary directory; the final step publishes to the selected output folder.
  Failures identify the failing step and never publish a successful workflow.
- `JobManager` now supports workflow and batch tasks, retains per-job details,
  records start/finish history, maps partial success to a distinct state, marks
  interrupted previous jobs and supports `Canceling`.
- `BatchExecutor` processes bounded input lists independently, detects duplicate
  inputs, applies filename patterns, avoids collisions, preserves successful
  documents on partial failure, supports ZIP output and sanitized retry data.
- `WorkflowStudioDialog`, `BatchDialog` and the expanded `JobCenterDialog`
  provide creation/editing, templates, validation, run controls, history,
  filtering/search, details and retry of eligible jobs.

### Local lifecycle

- Schema v3 adds workflows, version history and trash state. Explicit versions
  are copies of managed documents with revision metadata, SHA-256 and operation
  attribution. Restore creates a new version after preserving the current
  content; duplicate creates an independent managed document.
- Logical trash for managed documents and versions supports restore and explicit
  permanent deletion. External references cannot be trashed or deleted by the
  lifecycle service.
- `BackupService`/`backup.py` create a consistent SQLite snapshot, manifest and
  SHA-256 hashes for managed documents, drafts, workflows, versions and
  preferences; external references are recorded but not copied. Verification
  checks every hash and the database integrity. Restore extracts only into a new
  isolated folder and rewrites managed paths for the restored profile.

### Verification, printing and editor aids

- Official veraPDF 1.30.4 is installed by `scripts/install-verapdf.sh` with
  SHA-256 and GPG verification. Existing-PDF and post-conversion validation are
  exposed through `PdfaValidationDialog` and helper tests; conversion and
  validation remain separate facts.
- `PrintService`/`PrintDialog` provide native preview, native print dialog and
  print-ready PDF export with page range, paper size, orientation, fit/actual/
  custom scaling, margins and copies. Tests verify page geometry and rendered
  pixels without a physical printer.
- Existing direct image occurrences can be listed, extracted, replaced per
  occurrence and conservatively moved/resized/rotated for the simple q/cm/Do
  pattern. Shared XObjects are not globally replaced; unsupported placements
  remain read-only. Transform is rejected on rotated/cropped pages.
- Annotation additions/edits now generate deterministic `/AP /N` appearance
  streams for Square, Text, Highlight, Underline, Line and Ink; widgets,
  signature fields and unsupported annotations are preserved.
- `EditorOverlay` adds rulers, grid, guides, page/grid/object snapping, fine
  keyboard movement and point/mm/cm/inch display units. Grid/guides are visual
  aids and never exported.
- `ReconstructionService` uses Poppler word boxes for paragraph grouping and
  heading-size detection, with explicit fidelity warnings.
- `CommandPaletteDialog` (Ctrl+K) searches real actions, recents, saved
  workflows and settings locally.

### Verified behavior in this milestone

- Workflow validation rejects incompatible output/input types, each-mode merge,
  non-final multi-output steps, unsupported kinds and overlong definitions.
- Workflow OCR→text extraction publishes the expected text output and history;
  a failing input reports Step 1 and leaves no successful workflow result.
- Batch readme tests verify partial success (one valid + one invalid input),
  collision-safe publication with a preserved sentinel, and dialog submission.
- Version tests verify version numbers/hashes, restore-as-new, duplicate,
  external-reference safety, trash/restore/permanent deletion.
- Backup tests verify manifest counts, SHA-256 file verification, consistent DB
  snapshot, isolated restore, path rewriting and source-file preservation.
- veraPDF tests verify PASS for converted PDF/A and FAIL for a nonconformant
  source, with saved reports and no conformance claim on conversion alone.
- Print tests verify page range/A4/landscape/custom scale/copies, rendered
  content and invalid-range handling.
- Image tests verify direct/shared placement listing, extraction, per-occurrence
  replacement, transform rectangle geometry and source hash preservation.
- Annotation tests verify generated appearance streams and preservation.
- Editor-aid tests verify grid/guide/page/object snapping and unit conversion.
- Reconstruction tests verify heading/paragraph output and warnings.
- Mandatory local run: **25 suites, 234 executed cases, 234 passed, 0 failed,
  0 skipped** with `DOCFORGE_REQUIRE_HELPERS=1`,
  `DOCFORGE_REQUIRE_ADVANCED=1` and `DOCFORGE_REQUIRE_VERAPDF=1`.
- 0.6 Desktop CI run 49060610598 is green on Qt 6.8.3 with the official
  checksum/GPG-verified veraPDF 1.30.4 distribution, OCR/Office dependencies and
  all three mandatory gates; 25/25 suites passed with no `SKIP!` lines.

### Performance measurements

Measured with `docforge_performance` on Ubuntu 26.04, Qt 6.10.2, 200-page
synthetic fixture (145,835 bytes), offscreen platform:

| Metric | Value |
| --- | ---: |
| Startup proxy (Application + MainWindow construction) | 104 ms |
| Open small PDF | 8 ms |
| Thumbnails, small PDF | 205 ms |
| Search, small PDF | 113 ms |
| Open/close 10 × small PDF | 11 ms |
| Open 200-page synthetic PDF | 10 ms |
| Add 100 overlay objects | 89 ms |
| Flow 300 paragraphs (12 pages) | 23 ms |
| Compress job, small PDF | 90 ms |
| Workflow, 3 documents | 20 ms |
| Batch, 5 documents | 478 ms |
| RSS growth during measurement | 29,696 KiB |
| Temporary disk owned by task | 0 bytes |
| Output sample | 33,221 bytes |

These are environment-specific measurements, not performance guarantees. Cold
OS process startup is represented by the in-process startup proxy rather than a
separate process profiler.

### Defects found and fixed in 0.6

- Batch/workflow history initially lost the partial vs failed distinction;
  persisted status now preserves `partial`.
- Direct helper invocations read stdin while the desktop passes a plan path;
  attachments, decorations, blank removal and backups now support the plan-file
  contract consistently.
- The first workflow/attachment tests exposed null string bindings and missing
  form-layout row cleanup; these were normalized/fixed.
- Nested JSON job details were flattened into strings; detail serialization now
  preserves objects/arrays for workflow and batch history.
- Image editing initially omitted direct reportlab form-wrapped images; the
  supported direct-placement subset and its read-only boundary are explicit.
- Version restore needed path rewriting in restored profiles; restore now
  updates managed document/version/draft paths.
- Print copy handling could double copies; copies are now applied once in the
  painting loop with printer copy count fixed to one.

## 0.5.0 local document-processing parity

### Processing pipeline

- Added `OperationKind::DocumentTool` with a helper name, bounded helper
  arguments, a JSON plan, a staged primary output name and an optional
  validation password for intentionally encrypted results.
- The processor writes the plan inside the task-owned staging directory,
  overrides helper output paths to that directory, collects primary and
  secondary outputs (sidecars, reports, JSON/HTML comparisons, multiple table
  files), validates PDFs with `qpdf --check`, and publishes every file without
  overwriting existing documents.
- Non-PDF outputs are accepted only after helper-level validation (DOCX package
  structure, XLSX package content, CSV/text sidecars). Publication remains
  atomic on the destination filesystem.
- Added a generic `run_web_tool.py` bridge for the adapted web helpers, plus
  dedicated OCR and Office conversion helpers and a local text-comparison
  helper.
- `ProcessRunner` now starts each external tool in its own process group and
  terminates the whole group on cancellation or timeout. A regression test
  verifies that a spawned child does not survive cancellation.

### User-facing tools

- `DocumentToolsDialog` adds six themed tabs: OCR, Convert (Office to PDF,
  PDF to DOCX, PDF/A), Tables, Compare, Redact and Utilities (N-up/booklet,
  encryption/decryption, sanitization, attachment extraction).
- `FormDialog` lists AcroForm fields with type, value and constraints, submits
  real fill/flatten jobs and preserves signatures/read-only fields.
- `TechnicalInspectorDialog` presents page boxes, fonts and embedding, images,
  transparency, color spaces, layers, forms, annotations, declared PDF/A or
  PDF/X metadata and signature presence as a read-only structure. It states
  explicitly that this is not a conformance or signature-trust verdict.
- Inspection runs through `QtConcurrent` and `QFutureWatcher`, so slow
  documents do not block the GUI thread.
- The main window exposes Document tools, PDF forms and Technical inspector in
  the Tools menus and command bar; actions are enabled only for an open PDF.

### Verified behavior

- OCR: a synthetic 300-DPI scan produces a searchable PDF; `QPdfDocument` and
  the text sidecar recover the heading and year; the source hash is unchanged.
- Office: a generated DOCX converts through an isolated LibreOffice profile and
  extracts the expected heading and Romanian diacritics.
- PDF to DOCX: the produced package contains valid `word/document.xml` with the
  source headings and paragraphs.
- Tables: CSV and XLSX outputs contain the expected cells and preserve a literal
  `=SUM` as text, not a formula.
- PDF/A: qpdf validates the converted file, the XMP declares the requested part,
  and the report says validation was unavailable; no conformance is claimed.
- Forms: fill writes text, checkbox and choice values; read-only, required and
  invalid-choice requests fail with explicit reasons; flatten removes
  `/AcroForm` and all Widget annotations while keeping the rendered text.
- Redaction: the selected heading disappears, later pages remain, qpdf
  validates the output and the source hash is unchanged.
- Comparison: changed/removed/identical text results are machine-readable and
  HTML reports are written; visual comparison produces JSON/HTML reports.
- Imposition: N-up output has the expected page size; booklet output orders
  pages across two sides.
- Encryption/decryption: qpdf reports AES encryption and the decrypted copy
  extracts the original text.
- Sanitization: metadata/Info/XMP, OpenAction, AA, AF, Names, Perms, Outlines
  and AcroForm/widget structures are removed, while page text remains.
- Attachments: a synthetic embedded text file is extracted with its content.
- Technical inspection: form.pdf reports one page, PDF 1.7, one text field and
  font/box data; the dialog populates asynchronously.
- Dialog integration: `DocumentToolsDialog` submits a real PDF/A job through the
  job manager and updates its status; FormDialog submits a real fill job.
- Publication never overwrites a pre-existing output file (sentinel test).
- Mandatory local run: **21 suites, 193 executed cases, 193 passed, 0 failed,
  0 skipped** with `DOCFORGE_REQUIRE_HELPERS=1` and
  `DOCFORGE_REQUIRE_ADVANCED=1`.
- Desktop CI run 49052347107 is green on Qt 6.8.3 with OCRmyPDF/Pillow,
  LibreOffice, Tesseract English/Romanian and DejaVu fonts; 21/21 suites passed
  and the log contains no `SKIP!` lines.

### Defects found and fixed in 0.5

- Helper output paths could point outside staging when a dialog supplied an
  absolute secondary path; the processor now maps all known output keys to
  staged file names and rejects non-staged results.
- Cancellation terminated only the direct Python process, leaving OCR or
  LibreOffice children alive. Process-group termination now covers the tree.
- Timeout escalation used the operation timeout instead of the stop time, so a
  tool that ignored termination could hang. A dedicated stop timer now forces
  `SIGKILL` after a bounded grace period.
- Synchronous helper inspection blocked the GUI thread; dialogs now load
  inspection results asynchronously.
- The text-comparison HTML template used unescaped `%` characters, and the
  helper initially read the wrong JSON keys; both were corrected and covered.
- The attachments fixture used an obsolete pikepdf constructor; it now creates a
  valid embedded file specification.
- PDF-to-DOCX now launches OCRmyPDF through the helper interpreter and applies
  the same isolated profile/macro security flags as Office-to-PDF.
- Desktop CI: run 49036267794, Qt 6.8.3, helper venv installed; 14/14 suites
  passed (100%).
- Milestone commits: `3b0a2e4` implementation, `c8a2b49` documentation,
  `5a14537` CI include fix, `3202523` organizer drafts/workspace refinements,
  `59b8570` deterministic rendered-image test, `c462519` organizer draft load
  test.

## 0.4.0 native editing and document flow

### Native text

- Content-stream analysis now tracks CTM stack, text/line matrices, ToUnicode
  maps, simple and Type0/Identity-H fonts, widths, `Tc`, `Tw`, `Tz`, `Ts`, text
  rise, baselines and page rotation.
- Uniform multi-run lines (`Tj`/`TJ` inside one BT/ET block) are grouped into a
  single editable line; mixed fonts/sizes remain read-only.
- Rotated text is detected and replaced in place.
- Type0 composite fonts are editable when `/Identity-H` and an existing
  ToUnicode mapping are present; replacement is limited to characters already
  represented by the embedded subset. New glyphs are never invented.
- Replacement writes the new encoded string to the first operator and empties
  the remaining operators in the grouped line. The output is verified for new
  text, absence of old text, unaffected content and page geometry.
- Unsupported vertical CMaps, custom encodings without ToUnicode, missing widths
  and unavailable characters are explicitly read-only/rejected.

### Typography, flow and safety

- Paragraph spacing and first-line indentation are editable, serialized and
  included in preview/export line positions.
- Advisory collision detection covers page edges, overlay objects and existing
  page text; it never changes document content.
- `FlowDocument` implements explicit pagination by content rectangle, headers and
  footers with left/center/right alignment, `{page}`/`{pages}`, first-page
  suppression, starting page numbers, configurable spacing, images/tables,
  lists, indentation and explicit page breaks. Page preview uses the same
  renderer as export.
- Flowing drafts serialize HTML, page setup and header/footer settings and are
  recoverable through the drafts catalog.
- Editor draft format remains version 1 and tolerates missing new fields; legacy
  drafts without paragraph spacing, auto-height or instruction lists load with
  defaults. Unknown future versions are rejected rather than discarded.
- Existing annotation editing/deletion is supported for Square, Text note,
  Highlight, Underline and Line annotations. Widgets, signatures and unsupported
  subtypes are preserved. Edited annotations lose stale `/AP` streams so a
  conforming reader regenerates the appearance.

### Verification in this milestone

- New cases cover rotated replacement, multi-run replacement, Type0/Unicode
  existing-subset replacement and rejection of a missing glyph.
- Collision/paragraph layout, flow headers/footers/page numbers, explicit page
  breaks, first-page suppression, content-driven page-count changes and flowing
  draft round-trip are automated.
- Annotation manager editing/deletion and widget/AcroForm preservation are
  verified with qpdf.
- Mandatory helper-enabled local run: **20 suites, 169 executed cases, 169
  passed, 0 failed, 0 skipped**. Desktop CI for the 0.4 implementation (commit
  `3943fdd`) is green at run `49044086847` on Qt 6.8.3 with the helper venv and
  `DOCFORGE_REQUIRE_HELPERS=1`; 20/20 suites passed and the CI log contains no
  `SKIP!` lines.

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
- `tst_documenttools`: OCR, Office/PDF/DOCX conversion, tables, PDF/A,
  form fill/flatten, redaction, comparison, imposition, encryption,
  sanitization, attachments, technical inspection, dialog job publication and
  non-overwriting output; independent qpdf/Poppler/pikepdf/zipfile checks.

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

Desktop CI sets `DOCFORGE_REQUIRE_HELPERS=1`, `DOCFORGE_REQUIRE_ADVANCED=1` and
`DOCFORGE_REQUIRE_VERAPDF=1`. Mandatory acceptance tests fail instead of
skipping; the full run reports zero skips.

## Not verified

- Windows and macOS builds.
- PDF/A conformance is only claimed after an independent veraPDF PASS;
  conversion success alone remains insufficient.
- Digital-signature cryptographic validity, chain trust and revocation.
- OCR accuracy on arbitrary scans and languages beyond the installed Tesseract
  models.
- Fully WYSIWYG paginated flow editing, cryptographic signature trust, nested
  Form XObject image editing and in-place live-profile restore remain
  unimplemented.
- Performance measurements are representative only and were not recorded on
  Windows or macOS.
- Direct existing-annotation edits are not stored in editor drafts; they publish
  a new PDF through the job system.
- Exact reconstruction of arbitrary PDF layouts (the available reconstruction is
  explicitly approximate). Existing-image editing is limited to direct simple
  q/cm/Do placements; nested forms and complex matrices are read-only.
- Subjective visual design, platform-specific Windows/macOS behavior and
  third-party reader appearance remain manual.
- Distribution/licensing.
