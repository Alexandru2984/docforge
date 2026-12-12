# Milestone checklist

Updated: 2026-12-12

## Current milestone

Milestone B (version 0.2.0) — local processing engine. Milestone A is complete;
regression and documentation work for B is complete.

## Completed and verified

- [x] `AGENTS.md` project rules, including desktop interaction restrictions.
- [x] Independent `desktop/` CMake project with `dev`, `release`, `asan`
      presets; builds `docforge_desktop_lib` and `docforge-desktop` without the
      web backend.
- [x] Native Qt Widgets shell: menus, toolbar, tabs, home tab, outline dock,
      status bar, job progress, drag and drop, settings persistence.
- [x] Theme modes (system/light/dark) applied at runtime and persisted.
- [x] English and Romanian catalogs embedded from `translations/docforge_ro.ts`;
      language switching retranslates menus, toolbar, home tab and tabs
      (verified by `tst_mainwindow` and window inspection).
- [x] Custom PDF viewer: fit width/page, custom zoom, view rotation, lazy
      bounded rendering, selection with nearest-text clamping, copy, links,
      search navigation and highlights, thumbnails.
- [x] Recent documents, favorites and job history in SQLite with versioned
      migrations.
- [x] Tool discovery and local-tools report.
- [x] Async job manager with bounded queue, cancellation and job history.
- [x] Operations implemented and tested: merge, split (per page/chunks/ranges),
      extract, remove, reorder, rotate, reverse, odd/even, insert blanks,
      compress, text extraction, pages to images, images to PDF, metadata
      edit/strip, repair, linearize.
- [x] Staged output, `qpdf --check` validation, unique non-overwriting
      publication, source files preserved (hash check in `tst_processing`).
- [x] 10 CTest suites pass locally on Qt 6.10.2 / qpdf 12.3.2.
- [x] Real GNOME Wayland startup verified with window-only captures earlier in
      development.

## Known defects and limitations

- Interactive desktop automation is intentionally not used. Viewer and UI
  interaction paths are covered by Qt Test; a manual checklist is provided in
  `testing.md`.
- PDF documents protected by a non-empty password are rejected for processing
  rather than decrypted.
- `ocrmypdf`, `verapdf`, `img2pdf`, `pikepdf` and `reportlab` are not installed;
  OCR and PDF/A validation are not wired, LibreOffice and Tesseract are only
  detected.
- Compression with Ghostscript is exercised only when Ghostscript is present;
  lossless qpdf compression is the tested default.
- Windows and macOS builds have not been executed.

## Build and CI status

- Local `cmake --preset dev` + `cmake --build --preset dev` succeed.
- `ctest --test-dir build/dev` passes 10/10 suites.
- `.github/workflows/desktop-ci.yml` ran successfully on GitHub Actions for the
  `desktop` branch (Desktop CI, run 49029050967).

## External blockers

- Project license and redistribution decisions are unresolved; no release
  artifacts may be published.
- Missing optional tools limit OCR/PDF-A/Office features.

## Next recommended action

1. Follow the manual graphical checklist on GNOME Wayland for the final
   interaction pass.
2. Decide licensing before packaging or distributing binaries.
3. Wire OCR, PDF/A and Office conversion only after a project-scoped tool
   environment and output validators are available.
