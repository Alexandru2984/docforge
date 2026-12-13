# Milestone checklist

Updated: 2026-12-13

## Current milestone

Milestone 0.4.0 — Advanced native PDF editing, typography and document flow.
The 0.3 workspace is preserved. Native text now covers uniform multi-run lines,
rotated runs, ToUnicode/simple fonts and Type0 Identity-H subsets; collision and
paragraph layout, paginated flow documents with headers/footers/page numbers,
flow drafts and existing-annotation editing are implemented.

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
- [x] English and Romanian catalogs complete (741 messages, 0 unfinished).
- [x] 20 CTest suites / 169 test cases pass locally in the mandatory
      helper-enabled configuration (0 failed, 0 skipped).
- [x] Application-scoped acceptance coverage for editor, native text, geometry,
      organizer, library/drafts, annotations and flowing documents; see
      `coverage-matrix.md`.
- [x] Helper runtime created in `desktop/.venv` with pikepdf 10.18.4 and
      reportlab 5.1.3; helper scripts embedded in resources.
- [x] Window-only visual inspection in isolated profiles: dark editor and light
      home; no global input or full-screen capture.
- [x] Mandatory helper gating (`DOCFORGE_REQUIRE_HELPERS`) prevents silent skips
      in Desktop CI.

## Known limitations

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
- `ctest --test-dir build/dev` with `DOCFORGE_REQUIRE_HELPERS=1`: 20/20 suites,
  169/169 cases passed, 0 failed, 0 skipped.
- 0.4 Desktop CI is green at run 49044086847 on Qt 6.8.3 with the helper venv
  and `DOCFORGE_REQUIRE_HELPERS=1`: 20/20 suites, no `SKIP!` lines. The previous
  0.3 acceptance CI was green at run 49040043445.
- Milestone commits: `3b0a2e4` implementation, `c8a2b49` documentation,
  `5a14537` CI include fix, `3202523` organizer drafts/workspace refinements,
  `59b8570` deterministic rendered-image test, `c462519` organizer draft load
  test, `16fb635` automated acceptance workflows, `3943fdd` advanced native
  text/document flow implementation.

## External blockers

- Project license and redistribution decisions unresolved.
- Optional OCR/PDF-A/Office tools still missing.

## Next recommended action

1. Run the acceptance CI and correct environment differences.
2. Complete direct existing-annotation editing and richer reconstruction.
3. Add an explicit PDF-to-flowing-text reconstruction mode with fidelity
   warnings.
4. Decide licensing before packaging or distribution.
