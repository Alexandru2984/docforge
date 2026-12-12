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

## Milestone C — professional workspace and acceptance coverage (0.3.x) — current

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

## Later milestones

- Office format viewing/conversion with format-specific implementations.
- OCR through Tesseract/ocrmypdf in a project-scoped environment.
- PDF/A conversion and veraPDF validation.
- Printing, shared thumbnail dock, digital signature awareness.
