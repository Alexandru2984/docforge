# DocForge Desktop architecture

DocForge Desktop is a native, local-first document workspace written in C++23
with Qt 6 Widgets. It is an independent build entry point under `desktop/`; the
web backend, PostgreSQL and Drogon are not part of the desktop product.

## Targets

- `docforge_desktop_lib` — application library (core, PDF viewer, processing,
  UI).
- `docforge-desktop` — thin executable that initializes `QApplication`,
  resources, settings, the local database and `MainWindow`.
- `tst_*` — Qt Test executables registered with CTest.

## Layers

| Layer | Sources | Responsibility |
| --- | --- | --- |
| Core | `src/core` | Application paths, settings, SQLite storage, page selection and page plans, recent-file model |
| Application | `src/app` | Theme application, language/translator installation, lifecycle |
| PDF | `src/pdf` | Custom viewer widget, page layout math, tab document model, thumbnail list |
| Processing | `src/processing` | Tool discovery, bounded `QProcess` runner, typed operations, staging/validation/publication, job manager |
| UI | `src/ui` | Main window, home tab, tool dialogs, job center, dependency report, properties |

## Threading

- All widgets and document models live on the GUI thread.
- `QPdfPageRenderer` renders pages with multi-threaded rendering; rendering
  requests are bounded to the visible viewport plus a small margin.
- Document processing runs in `JobManager`'s `QThreadPool`. Each job owns a
  `Processor` instance and communicates through queued signals.
- The SQLite connection is GUI-thread only. Job history and recent files are
  recorded after a job finishes.

## Viewer

`PdfView` is a `QAbstractScrollArea` that does not use `QPdfView` directly.
This keeps control over layout, rotation, selection clamping, search highlights
and lazy rendering. Layout math lives in `ViewLayout` and is unit tested.

Coordinates from `QPdfDocument` text, selection and search results are
top-left oriented page coordinates in points. `PdfView` converts them to view
coordinates using the view rotation transform and the page rectangle.

## Processing pipeline

1. Validate the operation and input files.
2. Create a staging directory inside the destination directory so publication
   stays on one filesystem.
3. Run qpdf/Poppler/Ghostscript through `runProcess` with explicit arguments,
   bounded output, timeouts, cancellation checks and isolated working
   directories.
4. Validate PDF output (`qpdf --check` structure check, non-empty output).
5. Publish with a unique file name; an existing file is never overwritten.
6. Record the job in local history.

Source documents are only opened for reading. Every operation writes a new
file.

## Storage

- Application data, cache and logs resolve through `QStandardPaths`.
- `DOCFORGE_DESKTOP_HOME` overrides the data root for isolated tests and
  portable runs.
- SQLite schema version is tracked with `PRAGMA user_version`; version 1
  contains `recent_files`, `job_history` and `library_documents`.

## Localization

The UI is written with `tr()` and translated by an embedded
`docforge_ro.qm` catalog. `Application` installs the translator when Romanian
is selected or when the system locale is Romanian. Language changes emit
`LanguageChange`, and `MainWindow` retranslates all actions, menus, docks and
toolbar controls.
