# Privacy and security

## Local-first guarantees

- No account, login or cloud service exists in the desktop application.
- No telemetry, analytics, crash reporting or update checks.
- Document processing runs locally. A failed local operation never falls back
  to an upload.
- Documents are opened read-only. Output always goes to a new file.
- Document JavaScript, embedded files and automatic actions are not executed.

## External processes

- Tools run with argument arrays, never through a shell.
- Working directories and environments are controlled. `HOME`, temporary
  directories and XDG config, cache and data paths point inside the task
  directory.
- Output is bounded and timeouts are explicit. Unix cancellation signals the
  helper process group. Linux x86-64 blocks ordinary IPv4 and IPv6 socket
  creation in tools and their descendants. Filesystem access, Unix sockets
  and other local IPC retain ordinary account permissions. Processes that
  leave the owned group and Windows and macOS process trees are unverified.
- Only known executables discovered by `QStandardPaths` or the helper runtime
  are launched.
- The optional Python helper runs locally with `pikepdf`, `reportlab`,
  `ocrmypdf` and `Pillow`; OCR uses the locally installed Tesseract models. No
  network access is used by the scripts.
- veraPDF is installed once from the official distribution with checksum/GPG
  verification and runs as a bounded local subprocess. Validation does not
  contact certificate or timestamp URLs.
- Workflows, batch jobs, version history, trash and backups operate only on
  local files. Backup archives record external reference paths in the manifest
  but do not copy those files.
- LibreOffice conversions use a task-owned profile with macros disabled,
  `--headless`, `--norestore`, `--nolockcheck` and `--nodefault`.
- PDF/A conversion and redaction use local Ghostscript/Poppler processes; no
  conformance or forensic-erasure claim is made.

## Output safety

- Staging happens on the destination filesystem.
- Output is validated before publication.
- Staged operations publish each complete file using an atomic no-replace
  filesystem operation. Linux first tries a no-replace rename, then an
  exclusive hard link if the rename operation is unavailable. Publication
  fails if neither operation is supported. Processor jobs select a numeric
  suffix on collision. Flow and print export require the exact destination to
  be free. Multi-file publication can retain files already validated and
  published before a later failure.
- Temporary directories are task-owned and removed after the job.
- Original document bytes are not modified. Tests compare source hashes.

## Local data

- Settings, SQLite, drafts and managed library copies live under
  `QStandardPaths`, or under `DOCFORGE_DESKTOP_HOME` when set.
- One instance owns each application data root. A second instance using the
  same profile is rejected before database migration or job recovery.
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

- Native text replacement updates the text-showing operators for supported
  runs and compensates their advance to preserve later text positions.
  Unsupported text remains read-only.
- Annotation creation, editing and deletion publish a new output and preserve
  unrelated widgets and unsupported annotations. Supported additions and edits
  receive an appearance stream. Form operations and sanitization also publish
  a new output.
- Redaction rasterizes affected pages and replaces their original active text
  and page structures. Visible content outside selected areas remains in the
  page image. Unaffected pages can retain text, annotations and other page
  data. Reconstruction can drop catalog metadata, attachments and other
  document-level structures. Use the separate Sanitize copy action for
  document-wide cleanup. Redaction provides no forensic secure erasure.
- Sanitization removes metadata, JavaScript actions, embedded files, names,
  permissions, outlines and form structures on request; the UI states the
  scope before running.
- Version history stores explicit copies under application data. External
  library references are never moved, overwritten, versioned automatically or
  deleted by version/trash actions.
- Trash is logical and conservative. Permanent deletion requires an explicit
  confirmation and only removes identified, unshared files inside
  DocForge-managed storage. Unix deletion opens each directory without
  following symlinks. Filesystem and database changes have separate commit
  points. An interrupted operation can leave private unreferenced bytes.
- Backup inventories the SQLite snapshot and hashes each included file. A
  detected profile mutation or missing managed file prevents publication.
  Restore validates a database-derived archive inventory and writes a new
  isolated recovery directory. Supported editor and organizer drafts relink
  archived managed sources. External references and historical job paths keep
  their original paths. See [independent-review.md](independent-review.md) for
  consistency and crash-recovery limits.
- Existing-image editing replaces only the selected occurrence. Shared image
  resources are redirected per occurrence, and unsupported/nested placements
  remain read-only.
- Printing is never automatic: preview, native print dialog and print-ready PDF
  export require an explicit user action.
- Signature inspection remains structural only and must not be described as
  cryptographic validation or trusted identity.
- Flowing-document export uses Qt text layout and writes a new PDF; it does not
  round-trip DOCX or reconstruct arbitrary PDFs.

## Distribution

The project license and redistribution of linked or executed components are not
resolved. Do not publish release artifacts until that is decided.
