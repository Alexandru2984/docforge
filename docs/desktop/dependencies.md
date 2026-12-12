# Dependencies

## Required at build time

| Component | Verified version | Purpose |
| --- | --- | --- |
| Qt 6 | 6.10.2 | Widgets, PDF, SQL, Concurrent, PrintSupport |
| qpdf C++ library | 12.3.2 | Page counts, boxes, encryption detection, metadata, rewriting |
| CMake | 4.2.3 | Target-based build |
| Ninja | installed | Build backend |

## Required at run time

- qpdf executable — structural validation and page operations.
- Qt 6 shared libraries.

## Optional at run time

| Tool | Verified | Unlocks |
| --- | --- | --- |
| Poppler (`pdfinfo`, `pdftoppm`, `pdftotext`) | 26.01 | Text extraction, page rasterization |
| Ghostscript | 10.06 | Image downsampling compression |
| LibreOffice | 26.2 | Office conversion (detected, not yet wired to an operation) |
| Tesseract | 5.5 | OCR (detected, not yet wired to an operation) |
| Java | 17 | veraPDF launcher prerequisite |
| ocrmypdf | not installed | Searchable PDF output |
| veraPDF | not installed | PDF/A conformance validation |
| img2pdf | not installed | Lossless image-to-PDF helper |

Optional tools never block startup. Missing tools are reported in the local
tools dialog and disable only their own operations.

## Not used

- Drogon, PostgreSQL, browser engines, Electron/Tauri/CEF.
- Python packages `pikepdf`, `reportlab`, `img2pdf` (not installed; no
  desktop code imports them).
- Network services of any kind.
