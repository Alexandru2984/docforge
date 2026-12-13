# DocForge Desktop independent review

## 0.6.2 focused stabilization

The work began at a clean `desktop` checkout at
`841a353831c319ee9e30effb5b3ed27e8b7f29ba`, verified by
[Desktop CI 49106990663](https://github.com/Alexandru2984/docforge/actions/runs/49106990663).
The 0.6.1 baseline comprised 25 suites, 194 scenario checks and 50
suite setup and teardown checks. This milestone reused the Debug and sanitizer
build directories and added `desktop/build/audit-release`.

| ID | Severity | Confirmed issue and correction | Regression evidence |
| --- | --- | --- | --- |
| DF-13 | High | A second application could mark live job rows interrupted and run migrations concurrently. Application startup now holds a Qt profile lock from before SQLite initialization through dialog-worker and database shutdown. Explicit profile overrides use profile-local preferences. | `profileOwnershipAndCrashRecovery` uses independent processes, checks the live row and proves recovery after the owned test process is killed. |
| DF-14 | High | Re-adding a source as an external reference replaced an existing managed-copy association. Library upserts preserve an existing managed association and check their SQLite commit. Imports stage the copied PDF and use exclusive publication before registration. | The library workflow re-adds and reimports a source, then injects a registration failure with a SQLite trigger. It checks managed IDs, the file inventory, external-reference status and the original source bytes. |
| DF-15 | High | Draft deletion ignored SQLite failure and could delete a file outside draft storage or referenced by another record. The draft dialog uses the same ownership and reference checks as managed document deletion. Unix removal opens each directory without following symlinks and unlinks relative to the final directory descriptor. | `draftDeletionRequiresOwnershipAndSuccessfulCommit`, `failedDeletionPreservesTrash`, and the shared version test cover outside paths, shared references and SQL trigger failures. `failedVersionRecordRollsBackRestore` verifies original bytes and the retained safety revision when a restore record fails. |
| DF-16 | Medium | Publication required hard links even when Linux could atomically rename without replacement. Processing, reports, flow, print and backup files now share the Linux no-replace rename path with exclusive hard-link fallback. | Concurrent publication and exact-name failures check destination and source hashes. Local `strace` injection of `ENOSYS` for `renameat2` forced the fallback, and injecting `EACCES` for the fallback verified failure with staging preserved. |
| DF-17 | Medium | Restored editor and organizer drafts could still point to the original managed files. Restoration rewrites known source fields only for archived managed content and preserves explicit external references and historical job paths. Backup and restore staging remains owned by the application during helper cancellation. | Backup round-trip checks version bytes, workflows, editor and organizer drafts, managed source relinking and unchanged external and historical job paths. Archive cases reject duplicate members, malformed manifests, changed checksums, extra members and special-file entries. `backupFaultBoundaries` changes a synthetic database and managed file at the backup verification boundary, lowers an expansion limit, and injects a restore rename failure. |
| DF-18 | Medium | Graceful shutdown could drop queued worker completions after stopping the job pool. Shutdown now drains worker completions on the database owner thread. Pending editor drafts flush before close and a save failure is reported before leaving the editor. Version files use unique names so a leftover copy cannot block the next revision number. | `shutdownPersistsCanceledJobs` synchronizes on a synthetic running helper with a workflow and batch in the queue, then checks canceled records, empty staging destination and source bytes. `closesWithPendingDraft` exercises the window close path and reopens the serialized editor state. |
| DF-19 | Medium | The redaction prompt implied sanitization beyond the selected regions. The UI now describes rasterization, what remains visible and the separate Sanitize copy action. | `redactionKeepsUnselectedPageStructures` checks that document-level metadata and attachments are dropped, selected-page annotations are removed, and an unselected-page annotation and text remain. |
| DF-20 | High | Metadata editing passed a pointer from a temporary encoded filename to the qpdf writer, which later accessed the freed buffer during `write()`. Encoded paths now outlive the reader and writer. | `editsAndStripsMetadata` reproduced the heap-use-after-free under AddressSanitizer. It now also checks both outputs with qpdf, uses a Romanian directory name, preserves the page count and verifies the source hash. |

### Processing boundary

A private unprivileged Linux network namespace could not be created on the
test machine because the UID-map operation was denied. DocForge now uses a
per-process Linux x86-64 seccomp policy to deny IPv4 and IPv6 socket creation
by helpers and their children. The test creates no network connections and
verifies the inherited restriction alongside working Unix sockets. Helper
configuration, cache and data paths are task-local. Both LibreOffice conversion
paths disable macro execution in their disposable profiles.

This policy bounds ordinary helper networking. Filesystem access and local
IPC still use the account's operating-system permissions. The audit did not
establish full isolation from external references or local services. Windows
and macOS process trees and native builds remain unverified.

### Recovery boundaries and release status

- Profile locks coordinate cooperating versions and prevent concurrent startup
  recovery from rewriting another active history. Older versions and external
  editors do not participate. Overrides point to independent local settings.
- SQL failures were injected at import registration, revision creation,
  permanent deletion and draft deletion boundaries. SQLite and the
  filesystem retain independent commit points. An abrupt exit may leave an
  unreferenced private file or an empty restore container. Recovery leaves
  these bytes intact and does not automatically delete them.
- Managed deletion anchors directories on Unix. The account controlling the
  profile or the selected output directory can still change entries around
  operations. Atomic no-replace publication protects the destination name.
  Multi-file publication can retain a validated prefix when a later commit
  fails. Filesystems lacking both safe operations fail without copying over
  an existing target.
- Editor and organizer draft relinking is limited to well-formed known formats.
  Historical job paths and external source paths retain their original
  meaning. Automatic live-profile restoration remains deferred.
- Linux group cancellation covers members that remain in the owned process
  group. Abrupt application termination, escaped subprocess groups, full-disk
  conditions and filesystem power-loss behavior remain outside verification.
- Public distribution awaits project licensing and dependency redistribution
  decisions. Physical printer testing was intentionally excluded.

### Verification

- The mandatory Linux run executed 25 CTest suites and 258 Qt Test checks
  (208 scenarios and 50 suite setup and teardown checks). All passed. It
  reported zero failures, skips, expected failures or blacklisted checks. Use
  `--test-output-size-passed 65536` with `--output-junit` to retain the Qt
  totals for verbose suites.
- Focused ASan, UBSan and LeakSanitizer covered 7 suites and 114 checks
  (100 scenarios and 14 suite setup and teardown checks). The final run
  passed without suppressions with leak detection enabled. An earlier run
  found DF-20 and reported 5,752 bytes in 67 allocations during a test-side
  call to Qt 6.10.2 `QPdfDocument::getAllText` on the rasterized redaction
  page. The regression checks that page with independent Poppler text
  extraction and uses Qt PDF for raster validation and unaffected page text.
  The Qt PDF observation remains open for the dependency. Printing and the
  previously isolated CUPS leak were outside this focused sanitizer run.
- Clang-tidy 21.1.8 ran analyzer and focused bugprone checks on `Application`,
  `DocumentLifecycle`, `ProcessRunner`, `JobManager` and `Processor`. It
  reported no application findings and 15 filtered non-user diagnostics.
  GCC reported no compiler warnings in the rebuilt changed sources.
- Independent output checks used qpdf for PDF structure, Poppler for
  redacted-page text, Qt PDF for raster geometry, and veraPDF 1.30.4 for PDF/A.
  The restore test reopens SQLite, editor and organizer state and verifies
  version hashes and external and historical reference paths. Original hashes
  are checked in processing, cancellation, redaction and backup scenarios.
- The Romanian catalog has 1,624 entries, zero unfinished entries, and zero
  missing extracted keys or placeholder differences. Dynamic helper
  diagnostics can still contain English. No native Windows or macOS
  verification was performed.
- Debug and Release benchmarks used five paired samples. All ten isolated
  application startups closed gracefully. The exact fixtures, timings and
  process IDs are in [performance.md](performance.md).
- From the repository root, launch the verified Release build with
  `./desktop/build/audit-release/docforge-desktop`. The corresponding GitHub
  run can be selected by commit on the
  [Desktop CI workflow](https://github.com/Alexandru2984/docforge/actions/workflows/desktop-ci.yml?query=branch%3Adesktop).

---

## 0.6.1 baseline

- Clean `desktop` branch at `9ce442d78cff70fa6ec11ee9ea2841650bbcc5b1`. The remote branch matched the local checkout. The previous implementation commit was `ded64e1c8ef56c58b15f15e1c4447f7d88aebbf8`.
- GitHub reported success for [implementation CI](https://github.com/Alexandru2984/docforge/actions/runs/49060610598) and [documentation CI](https://github.com/Alexandru2984/docforge/actions/runs/49061118633) at those respective commits.
- Ubuntu 26.04.1 LTS, Linux x86-64, GCC 15.2.0, CMake 4.2.3, Ninja 1.13.2, Qt 6.10.2, qpdf 12.3.2 and Poppler 26.01.0. The optional toolchain includes Ghostscript 10.06.0, LibreOffice 26.2.7.3, Tesseract 5.5.0, Java 17.0.21.1, SQLite CLI 3.46.1 and project Python 3.14.4.
- The initial mandatory run passed 24 of 25 suites. The recorded baseline was 232 passed, 2 failed and 0 skipped out of 234 Qt Test checks. The two failures were Office fixture setup and PDF-to-DOCX conversion in the restricted execution environment. Both passed when the same baseline executable was rerun in the regular execution environment. The Qt Test total of 234 includes 50 suite setup and teardown checks.
- Independent build directories `desktop/build/audit` and `desktop/build/audit-asan`. All runtime fixtures and profiles in this review were synthetic and task-owned. The desktop CMake entry point builds independently of the web project.

## Confirmed findings

| ID | Severity | Component | Root cause and correction | Regression evidence |
| --- | --- | --- | --- | --- |
| DF-01 | High | Backup creation | Backup enumerated the live database before taking its SQLite snapshot and skipped missing managed files. Creation now enumerates the snapshot, checks for changes during the read, requires the referenced bytes, verifies the staged archive and publishes it without replacing an existing entry. | `backupFailsBeforePublishingMissingManagedContent` failed on the baseline and passed after the correction. `backupVerifyAndRestore` retains source hashes, workflow/version/draft records and the external references. |
| DF-02 | High | Backup verification and restore | The verifier checked a subset of ZIP entries. Restore opened the ZIP again and extracted even unverified entries. Both paths now validate an exact database-derived inventory, stream checksums, reject duplicates and non-files, bound expansion and stage restoration from the same open archive. | `backupRejectsUnexpectedArchiveMember` failed on the baseline and passed after the correction. Rejected archives leave the chosen restore directory empty. |
| DF-03 | High | Managed lifecycle | Permanent deletion could act on active records, remove files before SQL succeeded, recursively delete an entire versions directory and erase a file referenced by another revision. Deletion now requires the trash state, checks recorded paths, preserves shared files and removes known entries only after the database change. Version restore verifies the selected revision and requires a recoverable snapshot of the current content. | `deletingVersionPreservesSharedFile`, `trashAndPermanentDeletion`, `versionsAndRestore`, and the library workflow exercise synthetic managed files and external references. |
| DF-04 | High | Publication and workflows | File naming used a separate existence check followed by a rename. A failed final workflow item could leave an earlier output in the destination with no job output record. Publication now uses an atomic no-replace operation per file. Workflows process all inputs before publishing final outputs. Batch ZIPs are staged and verified, and item results record publication failures. | `publishesConcurrentOutputsWithDistinctNames`, `failingFinalItemKeepsWorkflowOutputsPrivate`, `batchReportsPartialSuccess`, and source hash assertions. |
| DF-05 | High | Native text | Substituting a different-width operand moved the text matrix for subsequent operators. Replacement now compensates the original advance with a text adjustment and tracks text state through graphics-state saves and restores. | `preservesFollowingTextPosition` checks new text, obsolete text, qpdf structure, a raster comparison of unaffected content and source hash. Poppler placed the marker at 80.5564 pt in the source, 178.0667 pt after the baseline edit and 80.5564 pt after the correction. Existing Unicode, rotated, mixed-font and multi-run tests also run. |
| DF-06 | High | Flow and print export | Flow export wrote straight to the selected filename and could replace an existing document. Print export exposed partial output and could succeed after skipping an unrenderable page. Fit-to-page used a second DPI multiplier and could clip the text out of the printable area. Both stage, reopen the output for validation and publish to the exact selected name without replacement. Print rendering bounds raster size and keeps the physical drawing rectangle. | `exportsFlowingDocument` checks that a second export leaves the first file intact. The print suite checks raster content, range, paper size, copies and job-independent print-ready PDF export. The asymmetric-margin regression checks actual graphics and repeat rendering. A Poppler raster from the intermediate print implementation was entirely blank. The corrected test composites transparent pixels onto white paper before measuring printed content. |
| DF-07 | High | Redaction | A plan with no valid regions could report a successful output with zero pages redacted. The helper now rejects empty or invalid regions and bounds raster size before calling Poppler. | `refusesToPublishAnEmptyRedaction` and `redactsTerms` check failure without output and successful removal of a synthetic marker with unaffected-page and source hash checks. |
| DF-08 | High | Process lifecycle | Cancellation first terminated the group gracefully and could stop waiting as soon as the leader exited, leaving another group member alive. Unix tools now receive a group kill while the leader is still tracked. Standard input closes explicitly and default working directories are task-owned. | `stopsHelperChildren` uses an owned short-lived child that ignores the graceful signal. Timeout, cancellation, output bounds and startup-failure cases run separately. |
| DF-09 | Medium | Helpers and passwords | Helper execution depended on a persistent script directory and the Python adapter accepted arbitrary tool names. Encrypted output validation sent the password in argv. Helpers now use private per-invocation extraction and an explicit adapter tool list. qpdf validation receives the password through its standard input with captured diagnostics disabled. | Existing helper integration and `encryptsAndDecrypts` and `batchEncryptsWithTransientPassword` checks. Direct local qpdf probes verified the standard-input mechanism using synthetic data. |
| DF-10 | Medium | Viewer | A capped render was cached under different dimensions from those used for painting. Zoom resets also left outstanding requests in Qt's internal renderer queue, and thumbnail generation rasterized on the UI thread. The display and renderer now share bounded size calculations. Page and thumbnail work use bounded queues in the Qt renderer and detach before the document closes. | `paintsCappedRenderAtHighZoom` checks viewport pixels, not just cache presence. Viewer, tab and native workflow tests cover opening, switching and teardown. A shutdown crash introduced during the change was traced to a tab signal emitted while its parent layout was being destroyed and fixed by blocking tab signals during teardown. LeakSanitizer also found thread allocations retained by Qt after renderer destruction. Switching to the single-threaded mode before disposal releases the Qt thread objects. |
| DF-11 | Medium | Drafts and SQLite | Saving individual flow or organizer drafts matched every draft of the same kind with an empty source path. Saving now also matches the draft file path and reports a metadata write failure. A failed migration closes the invalid connection. | `preservesMultipleDraftPaths`, `storesDrafts` and the existing draft recovery and document workflow suites. |
| DF-12 | Medium | Verification and performance | CTest success did not catch every Qt Test skip, and the benchmark included an unconditional thumbnail wait and accepted failed jobs as measurements. CI reads Qt Test totals, uses isolated suite profiles and pins the desktop actions. The benchmark checks completed work, measures actual renderer responses and samples staging bytes along with Linux process memory. | Mandatory CTest case totals, the benchmark executable and isolated X11 startup probes. |

## Boundaries and remaining verification

- The SQLite backup API protects a consistent database snapshot. File fingerprints and SQLite change detection catch concurrent changes observed during archive creation. A deterministic audit probe committed a synthetic library change through a second SQLite connection during archive verification. The writer detected the change and discarded the staged archive. A cross-process transaction across SQLite and managed files and broader crash testing remain open. Older archives receive the stricter inventory checks. Archives with missing or inconsistent content are rejected. Version 1 archives used a ZIP CRC for preferences. Version 2 also records the preferences SHA-256 and length.
- Restore writes a timestamped recovery directory with an isolated database and managed files. External reference file bytes are excluded. Historical job paths and source references inside existing draft content can still require manual relinking. Live-profile replacement remains deferred. An interrupted writer can leave task staging requiring inspection.
- Local subprocesses inherit ordinary operating-system access. Unix group termination covers processes that stay in the group. Windows process-tree behavior and adversarial directory substitution across all output paths remain unverified. Exact no-replace publication requires filesystem hard-link support.
- File ownership validation uses canonical paths plus explicit records. Path changes between validation and file operations are not covered by a filesystem transaction. Shared file tests cover logical records; interrupted deletion can leave orphaned bytes after the database update.
- Existing acceptance suites exercise PDF reading, overlays, native text and image edits, annotations, organizer, forms, redaction, comparison, OCR, conversion, attachments, printing, storage and automation. They do not prove behavior for all PDF or Office structures. Redaction checks requested active text and the selected raster regions. Its output can lose document-level structures, and the audit did not establish forensic removal of content outside the affected pages. Signature inspection reports presence and coverage. Certificate trust, revocation and qualified signatures remain unsupported.
- Full disk, crash-power-loss, hostile archive expansion limits, exhaustive external-link isolation, accessibility compliance, and native Windows/macOS build and runtime testing remain outside the verified results. Multi-instance history recovery and application-wide shutdown under a long-running helper were not fully stress-tested. Physical printer testing was intentionally excluded. Public distribution is blocked on licensing and redistribution decisions.
- Source/catalog comparison found 1,597 entries in the baseline catalog and zero unfinished entries. This establishes catalog completeness for extracted strings only. Python diagnostics and some strings outside Qt translation APIs remain English.

## Dependencies and provenance

- Independently downloaded the official [veraPDF 1.30.4 release archive](https://software.verapdf.org/rel/1.30/) and its detached signature into the audit build directory. SHA-256 `04415ef3f149526a3048b9889723e81320ddf013bd891bcc7f0f297f3eadcc23`. GPG reported a valid signature from fingerprint `13DD102B4DD69354D12DE5A83184863278B17FE7`, which matches the [vendor's published fingerprint](https://software.verapdf.org/). The existing installed executable reported 1.30.4. The artifact verification independently establishes the download provenance of this installer.
- Optional Python versions were pikepdf 10.18.4, reportlab 5.1.3, OCRmyPDF 16.13.0 and Pillow 13.0.0. CI uses a versioned Qt kit and a project venv. The trusted system dependency boundary remains documented in [dependencies.md](dependencies.md) and [third-party-components.md](third-party-components.md).
- Local Poppler package `26.01.0-2ubuntu0.3` exceeds the fixed version in [USN-8894-1](https://ubuntu.com/security/notices/USN-8894-1). Local Ghostscript package `10.06.0~dfsg-3ubuntu1.2` was recorded separately from the upstream version. These checks cover selected published advisories. They are not a complete dependency vulnerability inventory.

## Verification and resumption

The versioned executable is `desktop/build/audit/docforge-desktop` from the repository root. Start it with `./desktop/build/audit/docforge-desktop`. The current build command is `cmake --build desktop/build/audit --parallel 3` from the repository root. Desktop CI is keyed to the stabilization commit.

- Mandatory local verification passed 25 of 25 CTest suites and all 244 Qt Test checks, including 194 scenario checks and 50 suite setup/teardown checks. There were zero failures, skips, expected failures or blacklisted checks. The independent acceptance checks used qpdf, Qt PDF and Poppler to inspect selected generated files, with veraPDF 1.30.4 used for PDF/A conformance.
- The actual executable started and exited cleanly on an isolated X11 display with a synthetic PDF. Audit application PIDs were 3915763 (baseline), 3922195 (English/light), 3922232 (Romanian/dark) and 3937753 (final Romanian/dark). The isolated display used its own runtime and profile directories.
- Focused ASan, UBSan and LeakSanitizer verification passed 7 suites and 71 Qt Test checks. The first instrumentation configuration used non-position-independent compilation and failed Qt signal lookup. The focused run used GCC PIC compilation and non-PIE linking. Leak detection remained enabled and ran without suppressions after the Qt thread teardown correction. Adding the printing suite ran 78 passing assertions across eight suites and exposed a separate dependency leak. The unsuppressed printing process reported 400 bytes in 40 CUPS allocations from `_ppdCacheCreateWithPPD`. A standalone Qt QPrinter sample without DocForge reproduced the same allocation site. The focused print rerun passed with only `leak:_ppdCacheCreateWithPPD` suppressed, accounting for the same 40 allocations and 400 bytes. The unsuppressed result remains a dependency-level limitation.
- Clang-tidy 21.1.8 ran analyzer and focused bugprone checks on DocumentLifecycle, ProcessRunner and PdfView. It reported no findings in the analyzed application sources and counted seven diagnostics in dependency headers, filtered by the standard header scope. GCC emitted no warnings in the final changed sources.
- The Romanian catalog has 1,613 entries, zero unfinished entries and zero missing source keys or placeholder differences in the extracted comparison. The EN/RO widget tests exercise Romanian content including ă, â, î, ș and ț.
- The [first pinned Ubuntu 24.04 CI build](https://github.com/Alexandru2984/docforge/actions/runs/49106524894) exposed qpdf API differences in test readers. The handle declarations now permit inspection through the older API while keeping the same assertions.
- Measured results and differences from the earlier benchmark method are in [performance.md](performance.md).
