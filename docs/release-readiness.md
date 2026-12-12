# DocForge release readiness

Review date: December 12, 2026. Baseline: `75f12ed12b4544d0e2f661130102bdd7ba5fb753`.
Local and remote main matched. The deployed 1.7.0 source was
`b630ba24574b0300c1b5c8cebf55721128f3b2ca`. The
[baseline CI run](https://github.com/Alexandru2984/docforge/actions/runs/48932835595)
completed successfully. The [independent review](independent-review.md) records
the 1.7.0 evidence and original gaps.

The candidate is 1.7.1. Stable 2.0 requires completing the open release gates
listed below. The review used source tracing, independent PDF readers,
isolated PostgreSQL and API workflows, and ordinary scoped production checks.
All test accounts and documents were synthetic.

## Job output consistency and database recovery

| Original concern | Current implementation and evidence | Gate |
| --- | --- | --- |
| Partial visibility before job success | Migration 006 records a lease-specific file manifest before writes. Files are synced before an owner- and lease-locked transaction publishes every output, job result and final status together. The PostgreSQL suite checks ordered output IDs, stored bytes, hashes, thumbnails, folder placement, accounting and a partial batch summary. | Verified in isolation |
| Preparation or registration failure | The suite aborts preparation on a missing second file and aborts registration after the first insert on an unavailable source. Neither failure exposes rows. Active attempts retain their files. Reconciliation removes only exact abandoned manifest members and preserves a separately created storage file. | Verified in isolation |
| Cancellation, lease expiry, retry | A transaction holds the test account row while files are staged, then requests cancellation. Finalization rejects the canceled attempt. Another test expires a lease after staging, publishes through a replacement lease and reaps only the abandoned lease's files. | Verified in isolation |
| Database interruption | The suite interrupts a single isolated publisher connection while finalization is blocked on an account row. The attempt keeps its intent and files, and the pool recovers. Three additional disconnections exercise a single-slot pool. The 1.7 review separately started and stopped an entire isolated server. | Verified in isolation |
| Unknown commit result | The success transaction deletes the intent while inserting documents. A lost commit acknowledgment leaves recovery to the persisted intent and lease state. Tests cover a committed publication surviving reconciliation and a disconnected pre-commit publication getting reaped after expiry. Dropping only the commit acknowledgment has no deterministic integration fixture yet. | Partially verified. Reconcile only on positive database evidence. |
| Quota contention and version restoration | Two jobs compete for quota and one complete output set fits. Existing concurrent admission checks retain the three-job limit. A concurrent version restore test checks unique revision numbers and preserved bytes. | Verified in isolation |
| Deletion during processing | A missing source prevents registration and rolls back the output set. Source rows used for version restoration are checked under lock. Longer mixed workloads and deletion timing around external tools remain unmeasured. | Partially verified |
| Pre-006 orphan files | Recovery handles manifests created by the new lifecycle. Legacy files without a recorded owner and attempt require a separately authorized review. | Deliberately deferred |

## Authorization regression matrix

The synthetic users obtained browser sessions through ordinary invitations.
Chromium's Playwright API runner checked the status and contents listed below.
The specification lives at
[`frontend/e2e/authorization.spec.ts`](../frontend/e2e/authorization.spec.ts).

| Resource | Owner | Other member and administrator | Token scopes |
| --- | --- | --- | --- |
| Document, attachment download, thumbnail, metadata, versions | Read and download; rename or tag | Private reads return 404. Admin tag update returns 404. Anonymous reads return 401. | Document read can download. Document write can update tags. Job read cannot read a document directly. |
| Folders and tags | Create and rename folder and apply tags | Account folder list is scoped. A foreign folder rename and document tag change are denied. | Folder rename and delete require document write. |
| Editor and organizer drafts | Create and read both kinds | Foreign reads and edits return 404. | Document read and write are enforced by the draft routes. Not all operations were individually exercised with bearer credentials. |
| Workflow and history | Create, inspect, validate | Foreign workflow read, history and execution are denied. | Validation requires document read. Per-method bearer coverage remains partial. |
| Job status, batch output, comparison and PDF/A reports | Complete jobs, list results and download outputs | A foreign job and its reports return 404, including to a browser administrator. Cancellation is owner-scoped. | Job write submits work. Job read retrieves output. Neither scope grants the other. |
| Trash | Trash and restore synthetic output | Foreign restore denied. Trashed file and job downloads are unavailable until restoration. | Job read respects trash state. |
| Account security, tokens and administration | Session list and token creation/revocation. Admin session can read admin stats. | Members cannot access admin stats or revoke another account's token. | Bearer tokens cannot access admin stats, manage tokens or sessions, or edit the profile. A revoked token returns 401. |

Group and per-account boundaries are verified for these routes. The matrix
does not exhaust all mutations, administrative settings or account deletion.
The authorization findings and sensitive production workflow coverage remain
release gates for stable 2.0.

## Document-output regression matrix

| Previous gap | Evidence in this cycle | Status |
| --- | --- | --- |
| Overlay on rotated, mixed-size and offset pages | The qpdf rotation pipeline and overlay helper feed Poppler rasterization. Fixtures check selected pixel locations and visible dimensions, both page boxes, and the unchanged source rotation. | Verified for exported geometry. Browser multi-zoom and viewport equivalence remain partial. |
| Target-size and fidelity of compression | The isolated API compressed a 781,964-byte synthetic PDF to 66,837 bytes and correctly met a 100,000-byte target and missed a 5,000-byte target. Both downloads retained searchable text and an embedded image. Each request-to-download took 2.28 seconds in this single smoke run. | Verified for one small input. No comparable image-quality or memory benchmark. |
| Romanian OCR and multi-image order/fidelity | Three mixed JPEG/PNG pages retained order and pixel-identical embedded images. Extracted Romanian OCR text and its sidecar contained the intended wording. The Tesseract model produced legacy cedilla `ţ` for `ț` in one word. | Verified for the tested documents with the noted Unicode limitation |
| OCR-assisted DOCX and complex layout | Synthetic scan starts with no text and must produce editable WordprocessingML text. The release normalizes libmagic RTF recognition and restores native filename extensions for legacy Office conversion. Poppler extracted the expected content from synthetic RTF and ODS conversions. Complex columns/tables and broad Office fidelity remain open. | Partial |
| Radio appearances and inherited AcroForms | The same inherited field properties now drive inspection and validation. Fixtures verify a required hierarchical field, inherited maximum length and Unicode values. A radio group changes selection and its selected/unselected pixels remain identical after flattening. | Verified for the tested groups and fields. Complex list selections remain partial. |
| Rotated and scanned visual comparison | Rotated image-only fixtures verify unchanged and changed regions with no text layer present. | Verified for the tested fixture |
| Extracted image pixels, attachment relationships, damaged PDFs and scanned blanks | Three images extracted from the mixed-image PDF matched decoded source pixels. Blank removal kept the two marked raster pages and removed the all-white one. A broken cross-reference offset defeated normal analysis. Direct repair now requires an explicit signature acknowledgment in that situation and independently verifies recovered page text while preserving the original. Additional attachment relationships and damage patterns remain open. | Partial |
| Technical inspection of boxes, fonts, layers and complex resources | Overlay test checks boxes independently. Rich inspection structures remain outstanding. | Partial |
| PDF/A positives, invalid metadata, encryption, conversion failure | Ghostscript and veraPDF checks for 1b/2b/3b use a synthetic embedded Unicode font. Independent veraPDF rejects a false conformance declaration. The helper rejects password-protected inputs and checks output page counts before validation. | Verified for the tested fixtures |
| PDF/A report timeout, failure and unavailability | Tests exercise a missing validator, a simulated timeout and a simulated nonconformance report. Successful conversion remains distinct from conformance. Signed and additional color/font edge fixtures remain open. | Partial |
| Direct native annotations | Preserve 1.7 square and text-note support and retain unsupported annotations. Existing independent widget preservation tests remain. | Partial |

## Backup, dependencies, browser and release gates

- The installed backup entry point and verifier are root-owned. The account
  configuration is root-owned with application-group read access and the
  migration configuration is root-only. The backup verifies document paths,
  sizes and SHA-256 against the dump. Additional tests reject wrong sizes,
  wrong hashes, missing files and incomplete COPY input. The previous
  isolated restore matched a restored row to its file. The concurrent drill
  inserted a document between tar and dump, observed a retry, and restored
  the matching row, path, byte count and hash. A same-size file mutation
  caused verification to fail, left the rejected snapshot unpublished, and
  recorded a failed backup status.
- The backend inventory records selected installed Ubuntu package versions,
  C++ source revisions, native linkage and the veraPDF version in CI. The
  frontend SPDX artifact and enforcing npm audit remain. This is a practical
  inventory of installed dependencies, with transitive Java artifacts and
  production supply-chain attestation still open. See
  [third-party components](third-party-components.md).
- Hosted instrumentation includes address and undefined behavior checks
  for the lifecycle suite. Leak detection in the unit suite follows normal
  shutdown, while the PostgreSQL executable retains the 7.10 shutdown
  workaround. ThreadSanitizer and an instrumented full application/worker
  browser run remain open.
- Lighthouse thresholds and the public matrix remain unchanged. Baseline
  values are in the independent review. This candidate's run, and its browser
  coverage and measurements, are recorded under Release verification.
  Six isolated Chromium library-to-viewer-to-editor cycles disconnected
  all tracked document canvases and left no tracked live object URLs after
  returning to the library. Post-GC renderer JS heap was 11.9 MiB on the first
  return and 13.0 MiB on the last. This small sample does not measure renderer
  RSS, GPU memory or long-session behavior. Axe found invalid page labels,
  unnamed navigation controls and unfocusable scrolling regions. The
  workspace regression covers viewer, editor, organizer, annotations, forms
  and comparison, plus keyboard activation of the next-page control.
- Authenticated production smoke requires a dedicated synthetic account
  created through the application's invitation workflow. No such account
  was available during the observed baseline. Existing credentials and user
  documents were excluded.
- Server-side signing, qualified trust, PDF/X, tamper-proof archives, native
  applications and external processing are deferred. Resend still needs
  a dedicated authorized DocForge sender and credential. Manual invitation
  and reset workflows remain available.

## Release verification

The candidate must pass the hosted checks for its exact application source
before activation. The active source, production browser checks and rollback
artifact verification will be recorded here after activation. Expected
rollback restores the retained binaries, helpers and web root, restarts
only the DocForge services and keeps additive migration 006 intact. Run
reconciliation after restoring the newer worker if a prior binary holds
unresolved publication intents. Restore a backup only into an isolated target
for verification. See [deployment](deployment.md).
