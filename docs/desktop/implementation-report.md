# Implementation report

Updated: 2026-12-12

## Environment used

- Ubuntu (GNOME, Wayland) x86-64
- Qt 6.10.2 (Core, Gui, Widgets, Network, Sql, Pdf, Svg, Concurrent,
  PrintSupport, LinguistTools)
- qpdf 12.3.2 with the `qpdf::libqpdf` CMake package
- Poppler 26.01, Ghostscript 10.06, LibreOffice 26.2, Tesseract 5.5, Java 17
- GCC 15.2, CMake 4.2.3, Ninja
- Missing: ocrmypdf, veraPDF, img2pdf, pikepdf, reportlab

## What was implemented

### Application foundation

- `desktop/CMakeLists.txt` and `CMakePresets.json` produce an independent
  library and executable.
- `Application` initializes paths, settings, theme, translators and the SQLite
  database, and reports non-fatal history failures.
- `AppPaths` uses `QStandardPaths` and honors `DOCFORGE_DESKTOP_HOME`.
- `MainWindow` provides the home tab, document tabs, menus, toolbar, page and
  zoom controls, search bar, outline dock, job progress, recent menu, tool
  launchers, properties, dependency report and about dialog.

### PDF viewer

- `PdfView` implements page layout, lazy multi-threaded rendering with a
  bounded image cache, fit modes, zoom, view rotation, selection with
  nearest-text clamping, double-click word selection, copy, link activation,
  search highlights and result navigation.
- `PdfTab` owns the document, search, bookmark and link models, password retry,
  thumbnails and metadata.
- `ThumbnailList` renders thumbnails incrementally from a timer to avoid
  blocking.

### Processing

- `Capabilities` discovers qpdf, Poppler, Ghostscript, LibreOffice, Tesseract,
  Java, ocrmypdf, veraPDF and img2pdf, with version probing.
- `ProcessRunner` runs tools with controlled environment, bounded output,
  timeout and cancellation.
- `Processor` implements the operations listed in the milestone checklist using
  qpdf page operations, a minimal blank-page writer, Qt PDF rasterization and
  `QPdfWriter` for images to PDF.
- Output is staged next to the destination, checked with `qpdf --check`,
  published under a unique name and recorded in history.

### Localization

- `translations/docforge_ro.ts` contains 400 translated messages covering
  menus, dialogs, validation errors, tool names and status text. Romanian
  diacritics were verified in the compiled catalog and in rendered windows.

## Defects found and fixed during verification

- `QPdfSelection` has a private default constructor; the viewer now stores an
  optional selection.
- qpdf throws `QPDFExc(qpdf_e_password)` for encrypted files before
  `isEncrypted()` can be queried; the processor maps that code to the
  `encrypted_pdf` error.
- SQLite `NOT NULL` job error column failed for null strings; empty strings are
  stored instead.
- Recent-file ordering was unstable for equal timestamps; millisecond
  timestamps plus rowid ordering fix it.
- Search results arrive asynchronously; the first match is now selected when
  results become available, and the label stays consistent with the current
  match.
- Thumbnail visibility was inferred from `isVisibleTo()` before layout and was
  persisted as `false`; `PdfTab` now keeps explicit state and the action update
  is signal-blocked. A regression assertion covers default visibility.

## Verification performed

- `cmake --preset dev`, `cmake --build --preset dev`: success.
- `ctest --test-dir build/dev --output-on-failure`: 10/10 suites pass
  (`tst_pageselection`, `tst_pageplan`, `tst_viewlayout`, `tst_storage`,
  `tst_capabilities`, `tst_processrunner`, `tst_processing`, `tst_pdfview`,
  `tst_pdftab`, `tst_mainwindow`).
- Processing outputs validated with qpdf readers, `qpdf --check`, `pdftotext`
  and Qt image loading; fixture hashes unchanged.
- Desktop CI executed on GitHub Actions: configure, build and all tests passed
  (run 49027438077, Ubuntu runner, Qt 6.8.3, system qpdf).
- Real application launch on the GNOME Wayland session inspected through
  window-only captures: home tab, PDF rendering, tabs, toolbar, outline dock,
  status bar and Romanian/English text were visible. After the thumbnail fix,
  a fresh isolated launch showed the thumbnail strip rendering pages 1–2 next
  to the viewer with Romanian labels.

## Not verified

- Windows and macOS builds.
- OCR, PDF/A validation and Office conversion.
- Manual interaction checklist completion (the user performs desktop input).
