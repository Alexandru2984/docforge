# Milestone checklist

Updated: 2026-12-13

## Current milestone

Milestone 0.5.0 — Local document-processing parity. The 0.4 editor workspace is
preserved. OCR, Office-to-PDF, PDF-to-DOCX, table extraction, PDF/A conversion,
form filling/flattening, redaction, text/visual comparison, imposition,
encryption/decryption, sanitization, attachment extraction and a technical
inspector are implemented as local jobs with staged validation and
non-overwriting publication.

## Completed and verified locally

- [x] Token-based light/dark visual system, original SVG icon set, compact
      command bar, document toolbar, properties inspector and layers panel.
- [x] Viewer preserved: lazy bounded rendering, rotation, selection, search,
      links, outline, thumbnails and per-tab dirty marker.
- [x] Overlay editor: text, image, rectangle, ellipse, line, ink, highlight and
      stamp objects; move/resize/rotate; multi-select; group/ungroup; alignment;
      distribution; z-order; lock/visibility; copy/paste; duplicate to next page;
      undo/redo; layers and inspector.
- [x] Text properties: family, size, bold, italic, underline, strikeout,
      alignment (left/center/right/justify), wrapping, line spacing, color, fill,
      border, opacity, rotation, aspect lock, auto-height and fixed-height
      overflow warning.
- [x] Geometry stored in oriented page coordinates; export verified on simple,
      rotated, cropped and non-zero-origin pages by independent rasterization.
- [x] Genuine native text replacement for supported simple and Type0
      Identity-H runs, uniform multi-run lines and rotated text; extraction
      verification, absence of replaced text, and explicit rejection of missing
      glyphs/encodings.
- [x] Paragraph spacing, first-line indentation, advisory collision detection
      for page edges, overlay objects and existing text.
- [x] Paginated flowing documents with page preview, headers/footers, page
      numbers, first-page suppression, explicit page breaks and flow drafts.
- [x] Organizer: multiple sources, incremental thumbnails, drag reorder,
      multi-select, select all, duplicate, remove, rotate, reverse, blank pages,
      four-side crop, undo/redo, preview and export.
- [x] SQLite v2 library: references, managed copies, favorites, tags,
      collections, search/filter/sort, missing detection, import/reference/removal.
- [x] Editor and organizer drafts: debounced editor autosave, recovery prompt,
      source-change warning, rename, duplicate, delete and organizer plan
      save/load. Drafts are not auto-discarded.
- [x] Native annotations: square, text note, highlight, underline and line;
      append-only creation plus editing/deletion of supported existing
      annotations; form widgets, signatures and unsupported subtypes preserved.
- [x] New flowing-document mode with rich text, images, tables, page size,
      orientation, margins, lists, indentation, headers/footers, page numbers,
      explicit page breaks, automatic pagination, page preview and PDF export;
      flow-state drafts and approximate PDF-to-flowing reconstruction.
- [x] Local OCR through OCRmyPDF/Tesseract with English/Romanian language
      selection, extra installed languages, skip/redo/force modes, deskew,
      rotation correction and an optional text sidecar.
- [x] Office-to-PDF through an isolated LibreOffice profile with high macro
      security and a new output file; PDF-to-DOCX in text, best-effort layout
      and OCR-assisted modes, validated as a DOCX package.
- [x] Conservative table extraction to CSV/XLSX with formula-injection
      protection; PDF/A-1b/2b/3b conversion through Ghostscript with a report
      that distinguishes conversion from unavailable veraPDF validation.
- [x] AcroForm field inspection, filling and flattening through a real dialog,
      including inherited fields, choices, required/read-only constraints and
      appearance regeneration; widgets and signatures preserved when not
      explicitly flattened.
- [x] Region/term redaction with rasterization, sanitization and post-redaction
      text verification; the destructive trade-off is stated in the UI.
- [x] Text and bounded visual comparison with JSON and HTML reports.
- [x] N-up and saddle-stitch booklet imposition; AES-256 encryption/decryption;
      sanitization of metadata, JavaScript actions, embedded files, names,
      permissions, outlines and form structures; attachment extraction.
- [x] Read-only technical inspector for page boxes, fonts/embedding, images,
      transparency, color spaces, layers, forms, annotations, declared PDF/A or
      PDF/X metadata and signature presence, without a conformance or signature
      trust claim.
- [x] Generic `DocumentTool` operation with helper-owned staging, structural
      PDF validation, non-overwriting publication and job history.
- [x] Process-group cancellation stops helper children (OCR, LibreOffice,
      Ghostscript) instead of orphaning them.
- [x] English and Romanian catalogs complete (1049 messages, 0 unfinished).
- [x] 21 CTest suites / 193 test cases pass locally in the mandatory
      helper-enabled configuration (0 failed, 0 skipped).
- [x] Application-scoped acceptance coverage for editor, native text, geometry,
      organizer, library/drafts, annotations, flowing documents and document
      tools; see `coverage-matrix.md`.
- [x] Helper runtime created in `desktop/.venv` with pikepdf 10.18.4,
      reportlab 5.1.3, ocrmypdf 16.13.0 and Pillow 13.0.0; helper scripts
      embedded in resources and extracted to a task-owned cache.
- [x] Window-only visual inspection in isolated profiles: dark editor and light
      home; no global input or full-screen capture.
- [x] Mandatory helper gating (`DOCFORGE_REQUIRE_HELPERS`) prevents silent skips
      in Desktop CI.

## Known limitations

- PDF/A conversion is verified structurally and the output declares the
  requested part, but veraPDF is unavailable. No PDF/A conformance is claimed.
- OCR quality depends on the installed Tesseract models and source quality.
  Only English, Romanian and orientation data are installed on the verification
  machine. Force OCR rasterizes text pages and is documented as destructive.
- PDF-to-DOCX is a reconstruction, not a lossless round trip. Layout mode is
  explicitly best-effort; text mode favors editability over visual fidelity.
- Office conversion depends on LibreOffice filters and can differ from the
  authoring application's rendering. Office formats are not edited natively.
- Redaction rasterizes affected pages and removes their original text and
  structure. It is not forensic secure erasure, and unaffected pages retain
  their content.
- Table extraction is conservative and text-alignment based; complex merged,
  nested or scanned tables without OCR are not reconstructed.
- Comparison reports are aids, not semantic-equivalence or pixel-perfect
  certification. Visual comparison is bounded in pages and pixels.
- Signature inspection reports structure and coverage, not cryptographic
  integrity, chain trust or revocation.
- Encryption uses password-based AES-256; certificate encryption is not
  implemented. Permission flags are advisory for PDF readers.
- Attachments can be extracted but not added.
- Native text editing supports uniform multi-run lines, rotated text, simple
  fonts with ToUnicode/known encodings and Type0 `/Identity-H` fonts with an
  existing ToUnicode map. Vertical CMaps, other composite encodings, custom
  simple encodings without ToUnicode and mixed fonts/sizes on one line remain
  read-only.
- Type0 replacement is limited to characters already in the embedded subset; new
  glyphs are not embedded. Missing characters/replacements are rejected.
- Native editing is line-level; character-level PDF text reflow is not a
  complete rich-text engine.
- Existing image objects cannot yet be selected/replaced.
- Rulers, guides, optional grid/snapping and configurable units are not
  implemented.
- Existing annotation editing covers Square/Text note/Highlight/Underline/Line;
  FreeText/Ink editing, appearance generation and signature editing are not
  implemented. Edited annotations lose stale appearance streams so readers
  regenerate them. Annotation edits are published as new PDFs and are not
  embedded in editor drafts.
- Overlay collision detection is advisory and heuristic; it does not understand
  complete semantic layout. Explicit Fit text and overflow warnings exist.
- Flowing reconstruction remains approximate and loses original fonts, columns,
  images and exact layout; it is an explicit, warned operation.
- Flowing editing is continuous with a paginated preview, not a fully WYSIWYG
  page editor. Page numbers/headers are configurable and verified. First-page
  differences are limited to suppressing the header/footer, not distinct
  first-page text.
- Workspace panel visibility is saved through the window state; a layout reset
  action exists, but named workspaces do not.
- Windows and macOS builds have not been executed.
- Library import copy does not deduplicate identical files.
- No measured performance benchmarks were recorded; caches remain bounded.

## Build and CI status

- Local `cmake --preset dev` + `cmake --build --preset dev` succeed.
- `ctest --test-dir build/dev` with `DOCFORGE_REQUIRE_HELPERS=1`: 21/21 suites,
  193/193 cases passed, 0 failed, 0 skipped.
- 0.5 Desktop CI is green at run 49052347107 on Qt 6.8.3 with the helper venv,
  OCRmyPDF/Pillow, LibreOffice, Tesseract English/Romanian, DejaVu fonts,
  `DOCFORGE_REQUIRE_HELPERS=1` and `DOCFORGE_REQUIRE_ADVANCED=1`: 21/21 suites
  passed with no `SKIP!` lines. The 0.4 run was 49044086847 (20/20 suites).
- Milestone commits: `3b0a2e4` implementation, `c8a2b49` documentation,
  `5a14537` CI include fix, `3202523` organizer drafts/workspace refinements,
  `59b8570` deterministic rendered-image test, `c462519` organizer draft load
  test, `16fb635` automated acceptance workflows, `3943fdd` advanced native
  text/document flow implementation, `80031c4` 0.5 document tools,
  `b1d3920` CI helper Python selection.

## External blockers

- Project license and redistribution decisions unresolved.
- veraPDF is not available; PDF/A validation remains unavailable until an
  approved project-scoped distribution is provided.

## Next recommended action

1. Keep Desktop CI green with the provisioned OCR/Office dependencies and
   `DOCFORGE_REQUIRE_ADVANCED=1`; correct regressions.
2. Provide and verify an approved project-scoped veraPDF build before claiming
   PDF/A validation.
3. Decide licensing before packaging or distribution.
4. Address remaining editor limitations (existing image objects, guides,
   snapping, configurable units, fully WYSIWYG flow editing).
