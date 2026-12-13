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

## Milestone 0.5.0 — local document-processing parity — complete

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

- veraPDF was not yet provisioned; this limitation was resolved in 0.6.0 with
  a project-scoped verified official validator.
- OCR accuracy depends on the installed Tesseract models; only English,
  Romanian and orientation data are present on the verification machine.
- Signature inspection reports structure, not cryptographic validity, chain
  trust or revocation.
- Existing image-object editing, rulers/guides/snapping, configurable units and
  fully WYSIWYG paginated flow editing remain future work.

## Milestone 0.6.0 — automation, local lifecycle and professional reliability — current

Implemented:

- Native Workflow Studio with saved workflows, editable ordered steps,
  tool-specific parameters, built-in templates, validation and execution
  through the existing job manager.
- Workflow execution with each-document and combined modes, type-checks between
  steps, bounded step/operation budgets, staged intermediates, cancellation,
  failure-step reporting and execution details.
- Batch processing with multi-file input, folder import, drag-and-drop,
  duplicate detection, per-item output naming, partial success, failure lists,
  ZIP output and per-document retry eligibility.
- Job center filtering/search, active and persisted history tabs, step/batch
  details, retry of workflow and batch jobs, and interrupted-job recovery.
- Explicit managed-document version history with revision names/notes,
  comparison, non-destructive restore-as-new-version, duplicate-as-document,
  storage usage and trash.
- Local trash for managed documents and versions with restore, explicit
  permanent deletion and conservative defaults; external references remain
  untouched.
- Local backup and verified restoration into an isolated folder with a
  consistent SQLite snapshot, manifest, SHA-256 hashes, managed documents,
  drafts, workflows, versions and preferences. External references are listed
  in the manifest but their files are not copied.
- Project-scoped official veraPDF 1.30.4 with checksum and GPG verification;
  independent PDF/A validation for existing files and converted output.
- Native print preview, native print dialog and print-ready PDF export with
  page ranges, paper size, orientation, actual/fit/custom scaling, margins and
  copies.
- Direct existing-image occurrence listing, extraction, per-occurrence
  replacement and conservative q/cm/Do transform editing; shared resources are
  not replaced globally and nested/unsupported placements stay read-only.
- Annotation appearance-stream generation for supported additions and edits,
  including Ink editing, with widget/signature preservation.
- Editor rulers, grid, user guides, page/grid/object snapping, fine keyboard
  movement and point/mm/cm/inch display units.
- Improved approximate PDF reconstruction using Poppler word boxes, paragraph
  grouping and heading-size detection.
- Command palette (Ctrl+K) over real actions, recent documents, saved
  workflows and settings.
- Reproducible performance executable covering startup proxy, open/render,
  thumbnails, search, repeated open/close, overlay editing, flow pagination,
  job submission, workflow and batch execution, RSS growth and temporary disk.
- Desktop CI provisions OCR/Office tooling, veraPDF, Java and all mandatory
  environment gates.

Remaining in this milestone:

- Fully WYSIWYG paginated flowing editing; the current editor remains
  continuous with a paginated preview rather than a paginated page editor.
- Existing-image editing is limited to direct simple placements; nested Form
  XObjects, clipping-dependent placements and complex matrices stay read-only.
- Cryptographic signature integrity/trust/revocation verification is not
  implemented; the technical inspector reports structure and coverage only.
- Backup restoration is intentionally isolated and does not swap the live
  profile in place.
- Signature signing, hardware keys, connected mode and production integration
  remain out of scope.

## Later milestones

- Shared thumbnail dock, named workspaces and further editor polish.
- Office format viewing without conversion.
- Signature trust validation through an explicitly configured local service.
- Windows and macOS build verification.
