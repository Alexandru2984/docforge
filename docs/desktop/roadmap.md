# Roadmap

## Milestone A — native shell (0.1.0) — complete

- Independent CMake project, presets, resources, desktop entry.
- Theme support, English/Romanian UI, tabbed viewer, search, selection, links,
  outline, thumbnails, recent documents and SQLite storage.
- Qt Test suites and real graphical startup.

## Milestone B — local processing (0.2.0) — complete

- Tool discovery, async jobs, cancellation, timeouts, bounded output.
- Merge, split, extract/remove, reorder, rotate, reverse, odd/even, blank pages,
  compression, text extraction, page images, images to PDF, metadata, repair,
  linearize.
- Staged validation and non-overwriting publication.

## Milestone C — professional workspace and acceptance coverage (0.3.x) — complete

Implemented (including the automated acceptance expansion):

- Token-based light/dark themes, original SVG icon set, compact command bar,
  document toolbar, properties inspector and layers panel.
- Overlay editor: text, images, rectangles, ellipses, lines, ink, highlights,
  stamps, move/resize/rotate, multi-select, grouping, alignment, distribution,
  z-order, lock/visibility, copy/paste, duplicate to next page, undo/redo.
- Text wrapping, line spacing, auto-height and fixed-height overflow warnings.
- Genuine native text replacement for a verified simple-run subset, with
  in-place editing on the page.
- Vector overlay export via ReportLab + pikepdf, preserving original content;
  geometry verified on simple, rotated and cropped pages.
- Multi-source page organizer with thumbnails, drag reorder, multi-select,
  rotate, duplicate, remove, reverse, blank pages, four-side crop, undo/redo,
  preview and export.
- SQLite v2 library with references, managed copies, favorites, tags,
  collections, search/filter/sort and missing-file detection.
- Editor and organizer drafts: debounced editor autosave, recovery, rename,
  duplicate, delete, source-change warning, organizer plan save/load.
- Native annotation creation: square, text note, highlight, underline, line;
  append-only and preservation-safe.
- New flowing-document editor with rich text, images, tables, page size,
  orientation, margins, automatic pagination and PDF export.
- Application-scoped acceptance coverage for the complete editor, native text,
  geometry, organizer, library/draft, annotation and flowing-document workflows
  (20 suites, 157 cases, mandatory helper gating).

Remaining:

- Direct manipulation/editing of existing annotations and annotation appearance
  regeneration.
- Native text support for composite fonts, rotated runs and multi-run blocks.
- Approximate PDF text reconstruction into the flowing editor (implemented,
  fidelity-limited) needs richer paragraph/column detection.
- Page numbers/headers/footers in the new-document mode.
- Collision detection for overlay text (explicit "Fit text" action exists).

- Named workspaces; a reset action exists and persistence uses window state.
- Windows and macOS build verification.

## Milestone 0.4.0 — advanced native editing and document flow — complete

Implemented:

- ToUnicode-aware simple and Type0 `/Identity-H` text detection, multi-run
  uniform lines, rotated text, character/word spacing, horizontal scaling, text
  rise and accurate oriented geometry.
- Genuine multi-run replacement, existing-subset Unicode replacement, explicit
  rejection of missing glyphs/encodings.
- Paragraph spacing/indent, collision warnings, flow pagination, headers,
  footers, page numbers, explicit page breaks, page preview and flow drafts.
- Editing/deletion of supported existing annotations with widget/signature
  preservation.

Remaining:

- Embedded new-glyph font generation for characters outside the original subset.
- Vertical and non-Identity composite CMaps.
- Character-level PDF layout editing beyond line replacement and collision
  heuristics.
- Existing PDF image object selection/replacement, rulers/guides/snapping and
  configurable units.
- Fully paginated WYSIWYG flow editing; current flow editing is continuous with
  a paginated preview.
- Richer reconstruction (columns, images, tables, heading detection).

## Milestone 0.5.0 — local document-processing parity — current

Implemented:

- Local OCR through OCRmyPDF/Tesseract in the project-scoped helper runtime,
  with language selection (English/Romanian plus installed extras), skip/redo/
  force modes, deskew, rotation correction and an optional text sidecar.
- Office document to PDF conversion through an isolated LibreOffice profile
  with high macro security; PDF reconstruction to editable DOCX in text,
  best-effort layout and OCR-assisted modes.
- Conservative table detection to CSV/XLSX without formula execution.
- PDF/A-1b/2b/3b conversion through Ghostscript with an explicit report; a
  successful conversion is never presented as validated conformance.
- AcroForm inspection, filling and flattening through a real field dialog,
  including inherited fields, choices, required/read-only constraints and
  appearance regeneration.
- Region/term redaction with rasterization and post-redaction text
  verification; the destructive trade-off is stated in the UI.
- Text and bounded visual comparison with JSON and HTML reports.
- N-up/booklet imposition, AES encryption/decryption, sanitization and
  attachment extraction.
- Read-only technical inspector for page boxes, fonts/embedding, images,
  transparency, color spaces, layers, forms, annotations, declared PDF/A or
  PDF/X metadata and signature presence.
- Generic `DocumentTool` operation with staged output collection, structural
  PDF validation, non-overwriting publication and job history.
- Process-group cancellation so OCR, LibreOffice and Ghostscript children do
  not survive a canceled job.

Remaining in this milestone:

- veraPDF is not available; PDF/A validation cannot be claimed. The conversion
  report records validation as unavailable.
- OCR accuracy depends on the installed Tesseract models; only English,
  Romanian and orientation data are present on the verification machine.
- Signature inspection reports structure, not cryptographic validity, chain
  trust or revocation.
- Existing image-object editing, rulers/guides/snapping, configurable units and
  fully WYSIWYG paginated flow editing remain future work.

## Later milestones

- Printing integration and a shared thumbnail dock.
- Office format viewing without conversion.
- Signature trust validation through an explicitly configured local service.
- Windows and macOS build verification.
