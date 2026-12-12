# Testing

## Automated suites

Run:

```sh
ctest --test-dir build/dev --output-on-failure
```

| Suite | Covers |
| --- | --- |
| `tst_pageselection` | Page range grammar, `z`, duplicates, limits, rotation normalization |
| `tst_pageplan` | Ordered plans, blanks, crop margins, rotation, serialization, rejection paths |
| `tst_viewlayout` | Rotation-aware sizes, page stacking, centering, fit width/page, zoom clamping |
| `tst_storage` | Schema migration, recent files, favorites, job history, data-root override |
| `tst_capabilities` | Tool discovery, availability, version probing, summary |
| `tst_processrunner` | Process success, missing program, timeout, cancellation, output bound, controlled environment |
| `tst_processing` | All implemented operations with independent output validation |
| `tst_pdfview` | Rendered page pixels, drag selection, page navigation, zoom, view rotation |
| `tst_pdftab` | Document open, missing file, async search and navigation, thumbnails, metadata |
| `tst_mainwindow` | Home tab, tab opening, toolbar search, zoom/rotation, language, theme, closing |

`tst_processing` validates output independently of the processing code:

- qpdf C++ reader for page counts and page attributes;
- `qpdf --check` for structural validity;
- `pdftotext` for text and page order;
- Qt image loading for rendered pages;
- source SHA-256 hashes before and after the suite to prove sources were not
  modified.

## Fixtures

`desktop/tests/fixtures/generate.py` writes synthetic PDFs with mixed page
sizes, CropBox offsets, non-zero MediaBox origins and 90/180/270 page
rotations. No confidential documents or user data are used.

## Graphical verification

The application has been launched on the GNOME Wayland session and its window
was inspected (rendered page, toolbar, tabs, outline dock, Romanian and English
UI). Interactive input is not automated against the user's desktop; interaction
paths are exercised by Qt Test on the real widgets with the offscreen platform.

Manual checklist for a graphical session:

1. Launch `./build/dev/docforge-desktop fixtures/simple.pdf`.
2. Confirm thumbnails, outline dock, page navigation and zoom controls.
3. Search a word; confirm `n of m` and highlighted matches.
4. Drag across text and copy; confirm selection highlight.
5. Rotate the view left/right.
6. Open the local tools dialog and the job center.
7. Switch language to Romanian and back.
8. Run a merge job and verify the output file in the job center.
