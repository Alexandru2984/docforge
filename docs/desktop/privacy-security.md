# Privacy and security

## Local-first guarantees

- No account, login or cloud service exists in the desktop application.
- No telemetry, analytics, crash reporting or update checks.
- No network code path processes documents. The only network-related module is
  Qt Network, used for no application feature; a failed local operation never
  falls back to an upload.
- Documents are opened read-only. Output always goes to a new file.
- Document JavaScript, embedded files and automatic actions are not executed.

## External processes

- Tools run with argument arrays, never through a shell.
- Working directories and environments are controlled; `HOME` points to the
  task directory.
- Output is bounded, timeouts are explicit and cancellation terminates the
  process.
- Only known executables discovered by `QStandardPaths` are launched.

## Output safety

- Staging happens on the destination filesystem.
- Output is validated before publication.
- Publication never overwrites an existing file; a numeric suffix is used.
- Temporary directories are task-owned and removed after the job.

## Local data

- Settings and the SQLite database live under `QStandardPaths` locations, or
  under `DOCFORGE_DESKTOP_HOME` when set.
- The database contains recent-file paths, favorites, page counts and job
  history. It contains no document content.
- Clearing recent files keeps favorites unless explicitly disabled.

## Links and metadata

- External links are opened only for `http`, `https` and `mailto`; other schemes
  are blocked.
- Metadata editing uses qpdf and never executes metadata content.

## Distribution

The project license and redistribution of linked or executed components are
not resolved. Do not publish release artifacts until that is decided.
