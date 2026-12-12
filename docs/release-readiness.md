# DocForge release readiness

Review date: December 12, 2026. Baseline: `75f12ed12b4544d0e2f661130102bdd7ba5fb753`.
Local and remote main matched. The deployed 1.7.0 source was
`b630ba24574b0300c1b5c8cebf55721128f3b2ca`. The
[baseline CI run](https://github.com/Alexandru2984/docforge/actions/runs/48932835595)
completed successfully. The [independent review](independent-review.md) records
the 1.7.0 evidence and original gaps.

Production now serves 1.7.1. Stable 2.0 requires completing the open release gates
listed below. The review used source tracing, independent PDF readers,
isolated PostgreSQL and API workflows, and ordinary scoped production checks.
All test accounts and documents were synthetic.

## Job output consistency and database recovery

| Original concern | Current implementation and evidence | Gate |
| --- | --- | --- |
| Partial visibility before job success | Migration 006 records a lease-specific file manifest before writes. Files are synced before an owner- and lease-locked transaction publishes every output, job result and final status together. The PostgreSQL suite checks ordered output IDs, stored bytes, hashes, thumbnails, folder placement, accounting and a partial batch summary. | Verified in isolation |
| Preparation or registration failure | The suite aborts preparation on a missing second file and aborts registration after the first insert on an unavailable source. Neither failure exposes rows. Active attempts retain their files. Reconciliation removes only exact abandoned manifest members and preserves a separately created storage file. | Verified in isolation |
| Cancellation, lease expiry, retry | A transaction holds the test account row while files are staged, then requests cancellation. Finalization rejects the canceled attempt. Another test expires a lease after staging, publishes through a replacement lease and reaps only the abandoned lease's files. | Verified in isolation |
| Database interruption | The suite interrupts a single isolated publisher connection while finalization is blocked on an account row. The attempt keeps its intent and files, and the pool recovers. Three additional disconnections exercise a single-slot pool. In two full isolated PostgreSQL outages, nine sequential health calls per outage returned 503 and the same API process recovered after each restart. | Verified in isolation |
| Unknown commit result | The success transaction deletes the intent while inserting documents. A lost commit acknowledgment leaves recovery to the persisted intent and lease state. Tests cover a committed publication surviving reconciliation and a disconnected pre-commit publication getting reaped after expiry. Dropping only the commit acknowledgment has no deterministic integration fixture yet. | Partially verified. Reconcile only on positive database evidence. |
| Quota contention and version restoration | Two jobs compete for quota and one complete output set fits. Existing concurrent admission checks retain the three-job limit. A concurrent version restore test checks unique revision numbers and preserved bytes. An isolated 005-to-006 upgrade retained an existing document row, path and size. | Verified in isolation |
| Deletion during processing | A missing source prevents registration and rolls back the output set. Source rows used for version restoration are checked under lock. Longer mixed workloads and deletion timing around external tools remain unmeasured. | Partially verified |
| Pre-006 orphan files | Recovery handles manifests created by the new lifecycle. Legacy files without a recorded owner and attempt require a separately authorized review. | Deliberately deferred |

## Authorization regression matrix

The synthetic users obtained browser sessions through ordinary invitations.
Chromium's Playwright API runner checked the status and contents listed below.
The specification lives at
[`frontend/e2e/authorization.spec.ts`](../frontend/e2e/authorization.spec.ts).

| Resource | Owner | Other member and administrator | Token scopes |
| --- | --- | --- | --- |
| Document, attachment download, thumbnail, metadata, versions | Read, download and update tags or metadata | Private reads return 404. Admin tag update returns 404. Anonymous reads return 401. | Document read can download. Document write can update tags. Job read cannot read a document directly. |
| Folders and tags | Create and rename folder and apply tags | Account folder list is scoped. A foreign folder rename and document tag change are denied. | Folder rename and delete require document write. |
| Editor and organizer drafts | Create and read both kinds | Foreign reads and edits return 404. | Document read and write are enforced by the draft routes. Not all operations were individually exercised with bearer credentials. |
| Workflow and history | Create, inspect, validate | Foreign workflow read, history and execution are denied. | Validation requires document read. Per-method bearer coverage remains partial. |
| Job status, batch output, comparison and PDF/A reports | Complete jobs, list results and download outputs | A foreign job and its reports return 404, including to a browser administrator. Cancellation is owner-scoped. | Job write submits work. Job read retrieves output. Neither scope grants the other. |
| Trash | Trash and restore synthetic output | Foreign restore denied. Trashed file and job downloads are unavailable until restoration. | Job read respects trash state. |
| Account security, tokens and administration | Session list and token creation/revocation. Admin session can read admin stats. | Members cannot access admin stats or revoke another account's token. | Bearer tokens cannot access admin stats, manage tokens or sessions, or edit the profile. A revoked token returns 401. |

Group and per-account boundaries are verified for these routes. The matrix
does not exhaust all mutations, administrative settings or account deletion.
That remaining authorization coverage and authenticated production smoke are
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
| Technical inspection of boxes, fonts, layers and complex resources | An isolated inspection fixture verified all five offset page boxes, rotation, an embedded Unicode font, transparency, a named layer and an attachment against its declared structure. Poppler independently reported the boxes, rotation and embedded font. Nested resources and more complex attachment relationships remain open. | Partial |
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
  workaround. A one-thread ThreadSanitizer runtime probe succeeded locally.
  An instrumented application-level ThreadSanitizer run and a full
  instrumented worker/browser run remain open.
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

The deployed source is `f834494be414d6512ceb6d748167689efcac4526`, pushed
to `origin/main`. [GitHub Actions run 48970461326](https://github.com/Alexandru2984/docforge/actions/runs/48970461326)
passed for this exact commit before activation. Its pull-request dependency
review was skipped on the main-branch push.

| Verification | Result |
| --- | --- |
| C++ and database | 14 unit/subprocess checks and 9 isolated PostgreSQL tests passed. Hosted clang-tidy completed. AddressSanitizer and UndefinedBehaviorSanitizer passed for unit and PostgreSQL lifecycle checks. Unit leak detection passed. The PostgreSQL test executable exits before the libpqxx static-destruction path. |
| Python and PDF verification | 28 tests passed, including independent veraPDF conformance, nonconformance, malformed declaration, encrypted conversion rejection, radio appearances, OCR-assisted DOCX and backup manifest verification. |
| Frontend and supply chain | Type checking, 11 Vitest tests, Vite, SEO, gzip budgets and Lighthouse budgets passed. CI published frontend SPDX and runtime CycloneDX/linkage artifacts. The enforcing production npm audit reported zero advisories. |
| Isolated NGINX and browsers | 25 Chromium tests passed. Ten representative Firefox and ten WebKit tests passed. Coverage includes document rendering and downloads, keyboard interaction, bilingual public pages, the resource ownership matrix and direct PDF repair. |
| Public production browser | Chromium verified seven public routes at a mobile viewport, language switching, initial no-script navigation, a 404 with noindex, a redirect to the labeled login form and CSP. The public HTML referenced the staged JavaScript. The PDF.js worker returned JavaScript MIME, and anonymous document listing returned 401. |
| Production activation | Activated December 12, 2026 at 11:55:49 UTC. The live executables, updated helper, OpenAPI spec and web entry point matched the staged checksums. The running processes matched those executable files. Migrations 001–006 and runtime privileges were verified. The API health check reported working database and storage access. The active worker retained private networking, NoNewPrivileges, strict filesystem protection and its 3 GiB memory cap. |
| Backup and infrastructure | The established root-owned entry point produced a local pre-deployment backup. Its document-to-storage verification and archive checksums passed. Activation exchanged only the DocForge binaries, helpers, application metadata and web root, applied the additive DocForge migration and restarted only the DocForge API and worker. The backup timer and unrelated services were outside the restart and configuration scope. No authenticated production records were created for smoke tests. |

### Lighthouse mobile lab medians

Each route ran three times on the hosted runner. These are laboratory values.

| Route | LCP (ms) | CLS | TBT (ms) | Transferred bytes |
| --- | ---: | ---: | ---: | ---: |
| `/` | 2107 | 0.0008 | 5 | 182471 |
| `/ro` | 2259 | 0.0023 | 1 | 182864 |
| `/tools` | 2422 | 0.0008 | 16 | 183875 |
| `/tools/merge-pdf` | 2419 | 0.0008 | 3 | 183924 |

The local candidate bundle measured 164.7 KiB gzip for initial JavaScript,
11.2 KiB for CSS and 132.4 KiB for the lazy PDF.js chunk.

### Rollback

The activation preserved the prior 1.7.0 binary, helper, metadata and web
directories. The retained API, worker and HTML checksums were verified after
the exchange. The installed rollback procedure validates these checksums,
exchanges the directories, restarts the two DocForge services and checks
local 1.7.0 health.

```bash
sudo /opt/docforge/releases/stabilization-f834494be414d6512ceb6d748167689efcac4526/rollback.sh
```

Keep migration 006 during application rollback. Its manifests can be
reconciled by a later activation of 1.7.1. Verify the public browser after
rollback. See [deployment](deployment.md) for recovery boundaries.

### Stable 2.0 decision

1.7.1 is a stabilization release. The dedicated authenticated production
smoke, a deterministic lost-commit-acknowledgment drill, and the remaining
document-fidelity and authorization coverage are open gates for stable 2.0.
