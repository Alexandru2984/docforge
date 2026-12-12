# DocForge Desktop architecture

DocForge Desktop is a native, local-first document workspace written in C++23
with Qt 6 Widgets. It is an independent build entry point under `desktop/`; the
web backend, PostgreSQL and Drogon are not part of the desktop product.

## Targets

- `docforge_desktop_lib` — application library (core, PDF viewer, editor,
  processing, helper runtime, UI).
- `docforge-desktop` — thin executable that initializes `QApplication`,
  resources, settings, the local database and `MainWindow`.
- `tst_*` — Qt Test executables registered with CTest.

## Layers

| Layer | Sources | Responsibility |
| --- | --- | --- |
| Core | `src/core` | Application paths, settings, SQLite storage, page selection, page plans, recent files |
| Application | `src/app` | Theme tokens and stylesheet, SVG icon rendering, language and lifecycle |
| PDF | `src/pdf` | Viewer widget, page layout math, tab document model, thumbnails |
| Editor | `src/editor` | Overlay object model, undo, text layout, scene overlay, inspector, layers, native text detection, export plan |
| Processing | `src/processing` | Tool discovery, helper runtime, bounded `QProcess` runner, typed operations, staging/validation/publication, jobs |
| UI | `src/ui` | Main window, home, library, page organizer, drafts, annotation dialog, flowing-document editor, tool dialogs |

## Visual system

`Theme` exposes a token set (window, surface, panel, border, text, accent,
danger, warning, canvas, selection) and generates the light and dark palettes
plus the application stylesheet. `Icons` renders original SVG resources with
theme-appropriate colors and high-DPI pixmaps. The main window uses compact
menus, a primary toolbar, a contextual command bar, a document toolbar, a
document tab strip, dockable outline/thumbnail/properties/layers panels and a
compact status bar. Empty docks are hidden.

## Viewer geometry

`PdfView` is a `QAbstractScrollArea` with custom layout, lazy bounded rendering,
view rotation, selection clamping, search highlights and links. Coordinates from
`QPdfDocument` text, selection and search results are top-left oriented page
coordinates in points. `PdfView` exposes page rectangles and point mapping for
the overlay editor; overlays are stored in oriented page coordinates, never in
screen pixels.

## Overlay editor

- `EditorObject` holds stable page coordinates, rotation, opacity, grouping,
  locks, visibility, typography, colors, paths and images.
- `EditorDocument` owns objects, selection, groups, z-order, alignment,
  distribution, clipboard, snapshot-based undo/redo and draft serialization.
- `EditorOverlay` is a transparent child of the viewer viewport. It paints
  overlays and selection handles, handles move/resize/rotate, multi-selection,
  marquee selection, shape/text/ink creation and native-text run interaction.
- `EditorInspector` edits typography, geometry, appearance and overflow state.
- `EditorLayers` lists objects on the active page with visibility, lock, group,
  ordering and delete actions.

Overlay text is a visual object, not a replacement of original PDF text.

## Native text editing

`NativeTextService` asks the Python helper for supported text runs. The helper
parses page content streams and reports runs with font, encoding, size, oriented
rectangle and editability. The supported subset is deliberately narrow: simple
non-Type0 fonts, known single-byte encodings, one text-showing operator per
BT/ET block and horizontal runs after page rotation.

Editing a run creates a `TextReplacement`. Export replaces the string operand of
the text-showing operator and rebuilds the content stream, leaving unrelated
operators and pages untouched. Unsupported runs are marked read-only with a
reason. Characters the original encoding cannot represent are rejected with a
clear error; Unicode overlays use an embedded font instead.

## Export pipeline

Editor exports and organizer exports are `OperationKind::EditorExport` and
`OperationKind::OrganizePlan` jobs.

1. The UI serializes objects, laid-out text lines and text replacements to a
   plan JSON.
2. `Processor` writes the plan into a staging directory next to the output,
   adds the real output path, and runs the embedded helper through
   `HelperRuntime` with a bounded process and cancellation.
3. The editor helper preserves the original PDF content, generates a vector
   overlay PDF with ReportLab and places it on each page with pikepdf using
   CropBox coordinates and page rotation. Text replacements are applied first.
4. The organizer helper copies pages from multiple sources, applies rotation
   and display-space CropBox margins and inserts blank pages.
5. The result is validated with `qpdf --check`, published under a unique name
   and recorded in job history.

Original documents are never modified.

## Storage

SQLite schema version 2 contains:

- `recent_files`, `job_history` (version 1);
- `library_collections`, `library_items` (references, tags, favorites,
  collection, managed copy path, size, page count);
- `drafts` (kind, source, name, draft file, source mtime/size, update time).

Draft JSON files and managed library copies live under `QStandardPaths`,
overridable with `DOCFORGE_DESKTOP_HOME` for isolated tests and portable runs.

## Helper runtime

Python helpers are optional and discovered from `DOCFORGE_HELPER_PYTHON`, a
project `.venv`, or a system Python that already provides `pikepdf` and
`reportlab`. Scripts are embedded resources extracted into a versioned cache
directory. Missing helpers disable only helper-backed features; startup and
native qpdf operations continue to work.

## Threading

- Widgets, document models and the SQLite connection live on the GUI thread.
- Page rendering uses `QPdfPageRenderer` with bounded requests and a bounded
  image cache.
- Processing and helper jobs run in `JobManager`'s thread pool.
- Thumbnails render one page per timer tick.
