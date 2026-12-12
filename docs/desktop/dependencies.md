# Dependencies

## Required at build time

| Component | Verified version | Purpose |
| --- | --- | --- |
| Qt 6 | 6.10.2 locally, 6.8.3 in CI | Widgets, PDF, SQL, Concurrent, PrintSupport |
| qpdf C++ library | 12.3.2 locally, system in CI | Page facts, boxes, encryption detection, metadata, rewriting |
| CMake | 4.2.3 | Target-based build |
| Ninja | installed | Build backend |

## Required at run time

- qpdf executable for structural checks and page processing.
- Qt 6 shared libraries.

## Project-scoped helper runtime (optional)

Created in `desktop/.venv`; never installed globally.

| Package | Verified | Used for |
| --- | --- | --- |
| pikepdf | 10.18.4 | Overlay placement, page composition, native text content streams, annotations |
| reportlab | 5.1.3 | Vector overlay PDF generation with embedded TrueType fonts |

The app discovers the runtime from `DOCFORGE_HELPER_PYTHON` or a project
`.venv`. The helper scripts themselves are embedded in the application
resources. Missing helpers disable only helper-backed features.

## Optional external tools

| Tool | Verified | Unlocks |
| --- | --- | --- |
| Poppler (`pdfinfo`, `pdftoppm`, `pdftotext`) | 26.01 | Text extraction, page rasterization |
| Ghostscript | 10.06 | Image-downsampling compression |
| LibreOffice | 26.2 | Office conversion (detected, not wired) |
| Tesseract | 5.5 | OCR (detected, not wired) |
| Java | 17 | veraPDF prerequisite |
| ocrmypdf | not installed | Searchable PDF output |
| veraPDF | not installed | PDF/A validation |
| img2pdf | not installed | Lossless image-to-PDF helper |

## Fonts

ReportLab loads a TrueType family through fontconfig (`DejaVu Sans` fallback).
The development machine and CI image provide DejaVu. If the selected family
cannot be found, built-in Helvetica is used and characters outside Latin-1 are
rejected with a clear error rather than silently substituted.

## Not used

- Drogon, PostgreSQL, browser engines, Electron/Tauri/CEF.
- Network services of any kind.
