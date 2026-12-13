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
| Processing | `src/processing` | Tool discovery, helper runtime, bounded `QProcess` runner, typed operations, staging/validation/publication, jobs, printing, reconstruction and image inspection |
| Workflow | `src/workflow` | Workflow definitions/validation/templates, sequential executor and batch executor |
| UI | `src/ui` | Main window, home, library, page organizer, drafts, annotations, flow editor, document tools, forms, workflow studio, batch processing, versions, trash, backup, print, image editing, technical inspector and command palette |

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
- `EditorInspector` edits typography, paragraph spacing/indent, geometry,
  appearance, overflow and collision state.
- `EditorLayers` lists objects on the active page with visibility, lock, group,
  ordering and delete actions.
- Existing annotations can be inspected, edited and deleted for supported
  subtypes through `AnnotationManagerDialog`; widgets, signatures and
  unsupported subtypes remain untouched. Appearance streams are removed for
  edited annotations so conforming readers regenerate them.

Overlay text is a visual object, not a replacement of original PDF text.
Collision warnings cover page edges, other overlay objects and existing text
regions; they are advisory and never modify page content.

## Native text editing

`NativeTextService` asks the Python helper for supported text lines. The helper
parses content streams, text/line matrices, CTM stack, font resources,
ToUnicode maps, widths, character/word spacing, horizontal scaling, text rise
and page rotation. It groups uniform text-showing operators on one baseline
inside a BT/ET block, so multi-run `Tj`/`TJ` lines are handled as one editable
line. Rotated runs are supported when their font can be safely edited.

Supported fonts are simple fonts with widths plus ToUnicode or a known WinAnsi/
MacRoman/Standard encoding, and Type0 `/Identity-H` fonts with an existing
ToUnicode map and widths. Type0 editing is limited to characters already
present in the embedded subset; no new glyphs are injected. Mixed fonts/sizes
on one line, vertical writing, other CMaps and custom encodings without
ToUnicode stay read-only with a reason.

Editing creates a `TextReplacement` carrying the whole line's instruction
indices. Export writes the new encoded text to the first text-showing operator
and clears the remaining operators in the edited line, leaving unrelated
operators, pages and graphics untouched. Unsupported characters are rejected
with an explicit error. Unicode overlay text remains a separate capability.

`EditorDocument` also records existing page text bounds for advisory collision
checks and stores paragraph spacing, first-line indentation, auto-height and
overflow state.

## Document tools

`OperationKind::DocumentTool` drives local helpers through the same bounded
`QProcess` runner, staging and validation pipeline as native operations. The
processor writes a JSON plan inside the task-owned stage, confines all helper
outputs to that stage, validates PDFs with qpdf and collects sidecars, reports,
comparison files and multiple table files. Publication never overwrites an
existing document.

OCR, Office conversion, PDF-to-DOCX, tables, PDF/A, forms, redaction,
comparison, imposition, encryption, sanitization and attachment extraction are
implemented by helper scripts adapted from the verified web tools. PDF/A
conversion and validation are reported separately; veraPDF is optional and
currently unavailable. `InspectionService` runs read-only PDF inspection in a
worker future; `FormDialog` and `TechnicalInspectorDialog` update when it
finishes, keeping inspection off the GUI thread.

## Workflows and lifecycle

`Workflow` owns ordered validated steps and type propagation; `WorkflowExecutor`
runs each step through the same `Processor` staging/publication path using a
task-owned intermediate directory. `JobManager` owns workflow and batch tasks,
history details, cancellation and partial-success mapping. `BatchExecutor`
independently processes bounded inputs and preserves successful outputs when an
item fails.

`Database` schema v3 stores workflows, job details, version metadata and trash
state. `DocumentLifecycle` performs explicit managed-document version, restore,
trash and permanent-deletion operations; external references are excluded.
`BackupService` and the backup helper produce a consistent SQLite snapshot,
manifest and verified file hashes, and restore only into a new isolated folder.
`CommandPaletteDialog` searches existing actions and local catalog entries.

## Flowing documents

`FlowDocument` paginates a `QTextDocument` against explicit page size, margins,
header/footer bands and optional explicit page breaks. Export and preview use
the same pagination routine; viewport zoom never affects geometry. Headers and
footers support left/center/right text with `{page}` and `{pages}`, first-page
suppression and a configurable starting page number. Flowing drafts serialize
the HTML and page/header/footer configuration.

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
