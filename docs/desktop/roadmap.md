# Roadmap

## Milestone A — native shell (0.1.0)

- CMake project, presets, resources, desktop entry.
- Theme support (system/light/dark), English and Romanian UI.
- Tabbed PDF viewer with zoom, fit modes, view rotation, selection, copy,
  search, links, outline and thumbnails.
- Recent documents in SQLite, home tab, drag and drop.
- Qt Test suites and real graphical startup.

## Milestone B — local processing (0.2.0)

- Tool discovery and local-tools report.
- Async jobs, cancellation, timeouts, bounded output.
- Operations: merge, split, extract/remove pages, reorder, rotate, reverse,
  odd/even split, insert blank pages, compress, text extraction, pages to
  images, images to PDF, metadata edit/strip, repair, linearize.
- Staged validation and non-overwriting publication.
- Regression tests with independent output validation.

## Later candidates

- OCR through Tesseract/ocrmypdf when a project-scoped environment is
  available.
- Office conversion through LibreOffice, with explicit output validation.
- PDF/A conversion and veraPDF validation.
- Printing and page thumbnails in a shared dock.
- Password-protected document processing after a deliberate decryption flow.

Candidates are implemented only when a verified local tool and a tested output
check exist.
