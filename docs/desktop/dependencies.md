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
| pikepdf | 10.18.4 | Overlay placement, page composition, native text content streams, annotations, forms, encryption, sanitization, imposition |
| reportlab | 5.1.3 | Vector overlay PDF generation with embedded TrueType fonts |
| ocrmypdf | 16.13.0 | Local searchable-PDF creation through Tesseract |
| Pillow | 13.0.0 | Scan fixture generation and bounded visual-difference rendering |

The app discovers the runtime from `DOCFORGE_HELPER_PYTHON` or a project
`.venv`. The helper scripts themselves are embedded in the application
resources. Missing helpers disable only helper-backed features.

## Optional external tools

| Tool | Verified | Unlocks |
| --- | --- | --- |
| Poppler (`pdfinfo`, `pdftoppm`, `pdftotext`) | 26.01 | Text extraction, page rasterization |
| Ghostscript | 10.06 | Image-downsampling compression and PDF/A conversion |
| LibreOffice (`soffice`) | 26.2 | Office-to-PDF and PDF-to-DOCX through isolated profiles |
| Tesseract | 5.5 (`eng`, `ron`, `osd`) | OCR language data |
| Java | 17 | veraPDF prerequisite |
| veraPDF | 1.30.4 project-scoped | Independent PDF/A validation; installed through `scripts/install-verapdf.sh` with SHA-256 and GPG verification |
| img2pdf | not installed | Not used by the current helpers |
| OpenSSL | system | Cryptographic signing/verification is not integrated in this milestone |

veraPDF provenance: official distribution
`verapdf-greenfield-1.30.4-installer.zip`, SHA-256
`04415ef3f149526a3048b9889723e81320ddf013bd891bcc7f0f297f3eadcc23`, signed by
key fingerprint `13DD102B4DD69354D12DE5A83184863278B17FE7`. The repository
does not commit the validator binary; the installer script downloads it into the
git-ignored project directory. PDF/A conversion additionally uses Ghostscript.
`pdf_to_docx.py` and
`office_to_pdf.py` run LibreOffice with a task-owned profile, high macro
security, `--headless`, `--norestore`, `--nolockcheck` and `--nodefault`. OCR runs
through the helper interpreter (`sys.executable -m ocrmypdf`), not through an
assumed `PATH` entry.

## Fonts

ReportLab loads a TrueType family through fontconfig (`DejaVu Sans` fallback).
The development machine and CI image provide DejaVu. If the selected family
cannot be found, built-in Helvetica is used and characters outside Latin-1 are
rejected with a clear error rather than silently substituted.

## Not used

- Drogon, PostgreSQL, browser engines, Electron/Tauri/CEF.
- Network services of any kind.
