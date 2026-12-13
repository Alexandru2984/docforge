# Privacy and security

## Local-first guarantees

- No account, login or cloud service exists in the desktop application.
- No telemetry, analytics, crash reporting or update checks.
- No network code path processes documents. A failed local operation never
  falls back to an upload.
- Documents are opened read-only. Output always goes to a new file.
- Document JavaScript, embedded files and automatic actions are not executed.

## External processes

- Tools run with argument arrays, never through a shell.
- Working directories and environments are controlled; `HOME` points to the
  task directory.
- Output is bounded, timeouts are explicit and cancellation terminates the
  whole process group, including OCR, LibreOffice and Ghostscript children.
- Only known executables discovered by `QStandardPaths` or the helper runtime
  are launched.
- The optional Python helper runs locally with `pikepdf`, `reportlab`,
  `ocrmypdf` and `Pillow`; OCR uses the locally installed Tesseract models. No
  network access is used by the scripts.
- LibreOffice conversions use a task-owned profile, high macro security,
  `--headless`, `--norestore`, `--nolockcheck` and `--nodefault`.
- PDF/A conversion and redaction use local Ghostscript/Poppler processes; no
  conformance or forensic-erasure claim is made.

## Output safety

- Staging happens on the destination filesystem.
- Output is validated before publication.
- Publication never overwrites an existing file; a numeric suffix is used.
- Temporary directories are task-owned and removed after the job.
- Original document bytes are not modified. Tests compare source hashes.

## Local data

- Settings, SQLite, drafts and managed library copies live under
  `QStandardPaths`, or under `DOCFORGE_DESKTOP_HOME` when set.
- The database stores recent-file paths, favorites, library references/tags,
  draft metadata and job history. It does not store document content.
- Managed library copies are explicit copies inside the application data
  directory; removing a reference never deletes the original source.
- Drafts are never discarded automatically when a source changes or is missing.

## Links and metadata

- External links are opened only for `http`, `https` and `mailto`; other schemes
  are blocked.
- Metadata editing uses qpdf and never executes metadata content.

## Editing limits

- Native text replacement only changes the string operand of a supported text
  run; unsupported runs and structures remain untouched.
- Existing annotations and form widgets are preserved; annotation creation is
  append-only. Form filling/flattening and sanitization only change a new
  output copy, never the source.
- Redaction rasterizes affected pages and removes their original text and
  structure. It is intentionally destructive for those pages and is not
  presented as forensic secure erasure.
- Sanitization removes metadata, JavaScript actions, embedded files, names,
  permissions, outlines and form structures on request; the UI states the
  scope before running.
- Flowing-document export uses Qt text layout and writes a new PDF; it does not
  round-trip DOCX or reconstruct arbitrary PDFs.

## Distribution

The project license and redistribution of linked or executed components are not
resolved. Do not publish release artifacts until that is decided.
