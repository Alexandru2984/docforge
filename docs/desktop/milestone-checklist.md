# Milestone checklist

Updated: 2026-12-13

## Current milestone

Milestone 0.6.2 — Local reliability and security hardening. The Linux milestone
covers single-writer profiles, shutdown and job history, managed storage and
draft ownership, no-replace publication, isolated backup and restore, helper
network restrictions, and redaction scope. The build, verification results and
remaining release blockers are recorded in [independent-review.md](independent-review.md).
Debug and Release measurements are in [performance.md](performance.md).
Native Windows and macOS acceptance and licensing decisions remain open before
public distribution.

Milestone 0.6.1 — Independent Linux stabilization. The reference baseline and
regression evidence are preserved in the independent review.

Milestone 0.6.0 — Automation, local document lifecycle and professional
reliability. The 0.5 document-processing workspace is preserved. Workflow
Studio, batch processing, persisted job history, managed-document versions,
local trash, verified backup/restore, independent veraPDF validation, native
printing, existing-image editing, annotation appearance streams, editing aids
and improved reconstruction are implemented.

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
- [x] Workflow Studio creates, edits, duplicates, renames, deletes, saves and
      runs ordered workflows with tool-specific parameters, built-in templates,
      each/combined execution modes and saved definitions.
- [x] Workflow validation enforces bounded steps, compatible input/output types,
      first-step constraints, single-output intermediate steps and a bounded
      operation budget; execution reports the failing step and cleans its own
      staged intermediates.
- [x] Batch processing supports files, folders, drag-and-drop, duplicate
      detection, output naming patterns, collision-safe publication, partial
      success, per-item failure reporting, ZIP output and retry eligibility.
- [x] Job center filtering/search, active and persisted history, step/batch
      details, retry for workflow/batch jobs and interrupted-job recovery.
- [x] Explicit version history for managed documents, revision names/notes,
      text comparison, restore-as-new-version, duplicate-as-document, storage
      usage and trash; external references are never versioned or deleted.
- [x] Local trash for managed documents and versions with restore and explicit
      permanent deletion; no automatic aggressive cleanup.
- [x] Verified local backup and isolated restore with consistent SQLite
      snapshot, manifest, SHA-256 hashes, managed files, drafts, workflows,
      versions and preferences; external references are recorded but not copied.
- [x] Official project-scoped veraPDF 1.30.4 installed with SHA-256 and GPG
      verification; independent validation for existing PDF/A and converted
      output, including failure reports, timeout/unavailability handling.
- [x] Native print preview, native print dialog and print-ready PDF export with
      page ranges, paper size, orientation, fit/actual/custom scaling, margins
      and copies.
- [x] Direct existing-image occurrence list/extract/replace/transform with
      shared-resource safety and conservative read-only unsupported placements.
- [x] Annotation appearance-stream generation for supported additions/edits,
      Ink editing and preservation of widgets, signature fields and unsupported
      annotations.
- [x] Rulers, grid, user guides, page/grid/object snapping, fine keyboard
      movement and point/mm/cm/inch display units without changing document
      coordinates.
- [x] Improved approximate reconstruction with Poppler word boxes, paragraph
      grouping and heading-size detection.
- [x] Command palette (Ctrl+K) over real actions, recents, saved workflows and
      settings.
- [x] Reproducible performance executable with recorded measurements.
- [x] Additional attachment management (list/add/extract/remove) with untrusted
      name handling and signature/PDF/A warnings.
- [x] Romanian catalog checked against extracted source strings, with 1,613
      entries, zero unfinished entries and matching placeholders.
- [x] Independent mandatory Linux run passed 25 CTest suites and 244 Qt Test
      checks, with zero failures and zero skips.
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

- PDF/A conversion is verified structurally and independently validated by
  veraPDF 1.30.4 when installed. Conversion success and validation success are
  still reported separately; the project does not claim PDF/A conformance
  without a passing independent validation.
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
- Attachments can be listed, added, extracted and removed, but transformations
  may invalidate signatures or PDF/A conformance and are warned explicitly.
- Digital-signature inspection remains structural: presence, ByteRange coverage
  and modification indicators are reported, but cryptographic integrity,
  certificate-chain trust and revocation are not independently validated.
- Fully WYSIWYG paginated flow editing remains incomplete; the editor is
  continuous with a paginated preview. Image editing is limited to direct
  simple q/cm/Do placements; nested forms and complex matrices are read-only.
- Backup restoration is deliberately isolated; there is no in-place live-profile
  swap. Trash is conservative and has no automatic aggressive retention policy.
- Workspace guides are session-scoped, not persisted in editor drafts.
- Native text editing supports uniform multi-run lines, rotated text, simple
  fonts with ToUnicode/known encodings and Type0 `/Identity-H` fonts with an
  existing ToUnicode map. Vertical CMaps, other composite encodings, custom
  simple encodings without ToUnicode and mixed fonts/sizes on one line remain
  read-only.
- Type0 replacement is limited to characters already in the embedded subset; new
  glyphs are not embedded. Missing characters/replacements are rejected.
- Native editing is line-level; character-level PDF text reflow is not a
  complete rich-text engine.
- Existing-image editing is limited to direct simple q/cm/Do placements;
  nested Form XObjects, clipping-dependent placements and complex matrices
  remain read-only.
- Rulers, grid, guides, page/object snapping and point/mm/cm/inch units are
  implemented; guides are session-scoped rather than draft-persisted.
- Supported Square, Text note, Highlight, Underline, Line and Ink annotations
  receive appearance streams on creation or edit. FreeText and signature
  editing remain unsupported. Annotation edits publish new PDFs and stay
  outside persistent editor drafts.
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
- Performance checks and their measurement limits are recorded in [performance.md](performance.md).

## Build and CI status

- The 0.6.1 Debug audit build is in `desktop/build/audit`.
- CTest with all three mandatory dependency gates passed 25 suites and 244
  Qt Test checks. Focused sanitizer results, including the CUPS dependency
  finding, are recorded in [independent-review.md](independent-review.md).
- Current Desktop CI runs on each stabilization commit on the `desktop`
  branch and rejects skipped checks in the mandatory configuration.
- 0.6 Desktop CI is green at run 49060610598 on Qt 6.8.3 with official
  veraPDF 1.30.4 installed from the checksum/GPG-verified distribution,
  `DOCFORGE_REQUIRE_HELPERS=1`, `DOCFORGE_REQUIRE_ADVANCED=1` and
  `DOCFORGE_REQUIRE_VERAPDF=1`: 25/25 suites passed with no `SKIP!` lines. The
  0.5 run was 49052347107 (21/21 suites).
- Milestone commits: `3b0a2e4` implementation, `c8a2b49` documentation,
  `5a14537` CI include fix, `3202523` organizer drafts/workspace refinements,
  `59b8570` deterministic rendered-image test, `c462519` organizer draft load
  test, `16fb635` automated acceptance workflows, `3943fdd` advanced native
  text/document flow implementation, `80031c4` 0.5 document tools,
  `b1d3920` CI helper Python selection; `ded64e1` 0.6 automation and local
  lifecycle implementation.

## External blockers

- Project license and redistribution decisions unresolved.
- veraPDF 1.30.4 is provided project-scoped after checksum and GPG
  verification; no blocker remains for local PDF/A validation. Redistribution
  of the GPL-3.0 validator still requires a licensing decision.

## Next recommended action

Continue stabilization with native Windows and macOS builds, fault injection
for managed-file and SQLite recovery, and stronger external tool isolation.
Resolve the project license and distribution obligations before packaging.
