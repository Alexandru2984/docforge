# DocForge release readiness

## DocForge 2.0 release gates

The final review started from repository commit
`01463ba09472ad65775d9f2624b55b8bc4875348`
([baseline CI](https://github.com/Alexandru2984/docforge/actions/runs/48971406420))
and deployed 1.7.1 source `f834494be414d6512ceb6d748167689efcac4526`.
The release source and repository HEAD at activation were
`efa4adaf029a07b37a921fee09cfb5db88614f2a`. The report was recorded in a
subsequent documentation commit. The tests used synthetic users and documents,
private PostgreSQL databases, an isolated NGINX instance and independent
document readers. Public production verification used Chromium on the public
domain.

| Gate and original concern | Corrective implementation and verification | Final status and stable-release impact |
| --- | --- | --- |
| Uncertain commits and file visibility | A test-only Unix socket bridge distinguishes PostgreSQL's commit completion from the acknowledgment observed by libpqxx. `RetainsCommittedDocumentsWhenAcknowledgmentIsLost` observes an in-doubt result, verifies two committed outputs and their thumbnail, checks quota and job success, and exercises reconciliation and retries without duplicating output. `DefersReconciliationUntilDatabaseConfirmsAbortedAttempt` disconnects before commit, checks the absence of document rows, interrupts a separate reconciliation connection and checks that staged files remain until positive database evidence permits cleanup. The existing 006 manifest and atomic publication lifecycle remain in use. | Verified in isolation. Required gate passed. |
| Cancellation, failed workflows and quota contention | The PostgreSQL suite covers cancellation during staging, preparation and registration failures, concurrent finalization at the quota limit, stale and replacement attempts, repeated single-slot connection recovery, concurrent version restore, and permanent source deletion during an active attempt. It checks ordered batch results and quota together. A browser regression verifies that a failed downstream workflow step leaves its sources intact with no visible partial workflow output. The previous repeated isolated PostgreSQL restart drill remains valid. | Verified for the tested lifecycle. Required gate passed. Pre-006 unmanaged files remain outside reconciliation. |
| Account deletion and administrator updates | Account deletion serializes administrative account changes and captures active and trashed document and thumbnail keys before the database commit. Permanent trash deletion checks trash state inside the deletion statement. A concurrent change can no longer make it delete a restored document. Administrator settings validate the complete payload before committing it atomically. The authorization suite checks that an invalid multi-setting request preserves the existing setting and that an attempted deletion of the sole active administrator is denied. A PostgreSQL regression checks file removal for both active and trashed synthetic documents. | Verified in isolation. Required gate passed. |
| Private resources and token scopes | The matrix below uses browser sessions for the owner, an unrelated member and an administrator, plus dedicated scoped bearer tokens. Administrator sessions continue to honor ownership on private document content. | Verified for the exercised routes and methods. Required gate passed. |
| Editor and document fidelity | Browser geometry now has an independent Poppler comparison across zoom and responsive layout, using rotated and cropped pages, non-zero origins and mixed sizes. Inherited choice fields preserve export values, Unicode display labels and multiple selections through filling and flattening. Nested PDF form resources contribute font, color and image information to technical inspection. See the output matrix. | Verified for the supported fixtures. Required gate passed. |
| Backup consistency across publication | The installed root-owned backup and its verifier preserved the running job and manifest, with no visible documents, in a restored pending snapshot. A second isolated drill committed publication between storage archiving and the database dump. The backup detected the change, retried, and restored the successful job and both document paths, sizes, hashes and exact file bytes. The 2.0 maintenance loop requeued the restored interrupted job, removed only identified staged files and preserved an unmanaged synthetic file. | Verified in isolated restoration. Required gate passed. |
| Instrumentation and dependency inventory | See the exact-release CI evidence and inventory below. | Required verification completed within the documented coverage limits. |
| Production behavior and rollback | Public and dedicated authenticated acceptance on 2.0.0, with live and rollback artifact checksums verified. | Verified in production for the workflows and fixtures below. |

### Authorization regression matrix

See [authorization.spec.ts](../frontend/e2e/authorization.spec.ts). A private
resource queried through an unrelated member or administrator session remains
subject to account ownership. The matrix records representative method and
scope combinations, including read and write separation.

| Resource | Authorized result exercised | Denial and token boundaries exercised |
| --- | --- | --- |
| Documents, thumbnails, downloads, tags and folders | Owner lists and downloads own documents, applies tags and creates, renames and deletes folders. | Unrelated accounts and administrators receive 404 for private content. Anonymous reads receive 401. Document-read tokens can download. Folder and tag writes require document-write authority. |
| Editor and organizer drafts | Owner reads, updates and removes drafts, and duplicates an editor draft. | Foreign draft mutations return 404. Read-only and write-capable document tokens are checked separately. |
| Versions, duplication and trash | Owner reads lineage, restores an earlier version as a new revision, duplicates a document, then trashes, restores and permanently deletes synthetic documents. | Foreign mutations are denied. Job-output downloads of trashed documents are unavailable until restoration. |
| Workflows and history | Owner creates, updates, duplicates, validates, executes and deletes workflows and reads execution history. | Foreign workflow operations are denied. The regression exercises document- and job-scope separation, including execution. |
| Jobs, batch results, comparison and PDF/A reports | Owner submits and cancels jobs, reads batch status and downloads job outputs and reports. | Job reads and writes require their respective scopes. Foreign job mutations and report reads are denied, including for an administrator. |
| Profile, sessions, tokens and account deletion | Account owner edits their profile, manages sessions and tokens, and deletes their synthetic account. Revoked credentials lose access. | Bearer tokens cannot perform session-only account management. A foreign token cannot be revoked. The account deletion regression covers the last active administrator. |
| Administrative settings and users | An administrator can read settings and update a synthetic member's quota or verification state and issue a reset link. | Members and bearer tokens cannot administer. An invalid settings update leaves the prior value intact. Admin authority does not include private document access. |

### Document-output regression matrix

The 1.7.1 evidence below remains part of the regression baseline. This table
records the changes and verification added for 2.0.

| Previous gap | Evidence | Status and remaining limitation |
| --- | --- | --- |
| Editor geometry across zoom and viewport changes | [Editor browser test](../frontend/e2e/editor.spec.ts) checks normalized overlay positions at desktop, zoom and mobile sizes. Poppler checks the export's visible dimensions and expected pixels on mixed, rotated and cropped pages with non-zero origins. Source bytes are compared independently. | Verified for the supported fixture. |
| Mixed-content and target-size compression | [Tool browser tests](../frontend/e2e/tools.spec.ts) check valid output, page count, independent searchable text and color samples, and the reported byte size and target decision for possible and impossible targets. The fixture contains text, vector shapes, photographic texture, a scanned page and mixed sizes. Both jobs use the existing bounded worker and preserve original bytes. | Verified for this bounded workload. Quality and achievable size depend on input. The color samples do not establish perceptual quality for all scans. |
| Hierarchical, multiple-choice and list forms | [Form helper tests](../tests/python/test_form_helpers.py) check inherited flags, radio and list appearances, export values, Unicode labels, multiple selections and flattened visible rows using independent rasterization. | Verified for representative fields. Large-list display remains bounded by the widget area. |
| DOCX and Office | [Conversion helper tests](../tests/python/test_conversion_helpers.py) inspect editable WordprocessingML for a scanned OCR fixture and for a two-column/table fixture. An isolated Office-to-PDF XLSX smoke independently extracts the fixture cell text from PDF and checks the original XLSX bytes. Earlier isolated RTF and ODS results remain applicable. | Verified for the tested inputs. Complex layout reconstruction remains best-effort. |
| Attachment relationships, nested resources and damage patterns | A nested Form XObject fixture verifies an embedded font and image dimensions. An older pikepdf API caused resource traversal to stop on CI. The compatible dictionary iteration passed locally with pikepdf 8.7.1 and 10.3.0. An associated named `/AF` attachment is independently extracted and matched byte for byte. Existing Poppler checks cover page boxes and embedded fonts. The isolated application test repairs a broken cross-reference offset after explicit signature acknowledgment. A separate qpdf and Poppler drill verified both an incorrect offset and a missing final marker, with two preserved pages, exact extracted text and unchanged source bytes. | Verified for named attachments and the tested PDF damage. Other attachment relationships and arbitrarily damaged files remain outside this evidence. |
| Signed and embedded-font/color PDF/A | A synthetic signed file verified with `pdfsig` under a local fixture certificate is rejected for conversion without acknowledgment. The confirmed operation produces an unsigned file independently validated as PDF/A-2b, while the original bytes and signature remain intact. A separate ICCBased sRGB and embedded Unicode font fixture passes veraPDF and preserves independently extracted text. | Verified with real veraPDF in isolation. The fixture establishes cryptographic integrity evidence only, without certificate trust or qualification. |
| PDF/A negatives and timeout | The helper tests retain false profile and nonconformance cases, conversion failure, encrypted input, missing validator and a simulated validator timeout. | Verified for these cases. Conversion and conformance remain separate results. |
| Native annotations and widget preservation | An isolated Chromium drill moved and resized a square and a text note on a rotated page with offset boxes. Independent PDF inspection confirmed geometry, color, opacity, text and original identities. An unsupported underline and an AcroForm widget survived. The [form helper tests](../tests/python/test_form_helpers.py) verify explicit annotation deletion and widget preservation. | Verified for the supported existing types. Other types remain outside direct manipulation. |

### Hosted and local release verification

The exact release commit passed
[GitHub Actions run 49009687397](https://github.com/Alexandru2984/docforge/actions/runs/49009687397).
The pull-request dependency review job is skipped on pushes to main. The
production npm audit runs separately.

| Verification | Result |
| --- | --- |
| Native and PostgreSQL | 14 native unit and subprocess checks and 13 isolated PostgreSQL integration checks passed. The transport fixture observed all three intended connection faults. Scoped clang-tidy completed. |
| Sanitizers | AddressSanitizer and UndefinedBehaviorSanitizer passed for the unit and PostgreSQL lifecycle suites. The production-like browser suite exercised instrumented API and worker processes and checked their logs. ThreadSanitizer completed the PostgreSQL lifecycle suite. LeakSanitizer checked normal unit teardown. The PostgreSQL test executable and the services keep the documented libpqxx 7.10 shutdown workaround, which limits exit-time leak coverage for those processes. |
| Python | All 31 helper tests passed locally and in CI. The pikepdf compatibility regression reproduced under 8.7.1 and passed with the correction. |
| Frontend | Type checking, 11 Vitest tests, Vite, SEO, gzip budgets and Lighthouse budgets passed. The production npm audit reported zero advisories. |
| NGINX and browsers | 28 Chromium tests passed against isolated NGINX and PostgreSQL. Eleven Firefox and eleven WebKit tests passed for representative public pages, authentication, downloads and editor/organizer behavior. |
| Dependency artifacts | Frontend SPDX, runtime CycloneDX and native linkages were published by CI. |

The runtime inventory records native package versions and binary linkage,
selected Python runtime packages, packaged JREs when available, the validator
archive hash and embedded Maven coordinates. The production inventory includes
Ubuntu OpenJDK 25.0.5.1, the default executable used by the validator launcher,
and the separately installed OpenJDK 17 package. Frontend SPDX and full commit
pins for GitHub Actions remain part of the pipeline. The hosted artifact contains 50
Debian package records, 20 Maven components and four other identified
components. GitHub emitted a Node.js 20 deprecation annotation for pinned
actions and ran them on its Node.js 24 runtime. The advisory review compared
Ubuntu backports and checked the installed veraPDF Jackson versions and
applicable input path. The hosted inventory describes the tested runner.
The staged SHA-256 manifest identifies the production artifacts.
See the [dependency review](third-party-components.md) for applicability evidence.

Chromium axe smoke checks cover the viewer, editor, organizer, annotations,
forms, comparison, Workflow Studio and administration. The comparison test
also activates a page-navigation button by keyboard. Automated results cover
the assertions and test states in the suite. Six isolated Chromium
library-to-viewer-to-editor cycles left no tracked document canvases attached
and no tracked live object URLs after each return. Post-GC renderer JS heap
ranged from 5.9 to 6.9 MiB and finished at 6.5 MiB. The memory measurement
covers renderer JS heap during this six-cycle workload. Full assistive-technology
evaluation remains outside the test scope.

### Lighthouse mobile lab medians

Each public route ran three times. Thresholds remain in the existing workflow.

| Route | LCP (ms) | CLS | TBT (ms) | Transferred bytes |
| --- | ---: | ---: | ---: | ---: |
| `/` | 2018 | 0.0008 | 32 | 182442 |
| `/ro` | 2108 | 0.0023 | 14 | 182836 |
| `/tools` | 2428 | 0.0008 | 40 | 183847 |
| `/tools/merge-pdf` | 2437 | 0.0008 | 27 | 183894 |

The exact-release local build measured 164.8 KiB gzip for initial JavaScript,
11.2 KiB for CSS and 132.4 KiB for the lazy PDF.js chunk. The SEO check covered
82 sitemap URLs including 74 localized tool pages.

### Production activation and rollback

DocForge 2.0.0 was activated on December 12, 2026 at 18:35:05 UTC after the
scoped production backup passed the installed document-to-storage verifier
and archive checksum checks. The release manifest matched the live API,
worker, Python inspection helper, OpenAPI spec and web entry point. The
running executable paths and retained 1.7.1 artifact hashes also matched.
Production has migrations 001–006 and the runtime role's DML access to
the publication table. This release applied no migration.

Chromium against `https://docforge.micutu.com` verified seven responsive
public routes, their rendered English or Romanian headings, canonical and
alternate metadata, language switching, initial no-script navigation, a
404 with noindex and the redirect to the labeled login form. It verified that
the HTML served the staged 2.0 bundle, CSP allowed the PDF.js worker with
JavaScript MIME, private document listing required authentication, and
`/health` reported 2.0.0 with working database and storage access.

Deployment exchanged the DocForge binaries, helpers, application metadata
and web root and restarted the DocForge API and worker. Worker private
networking, NoNewPrivileges, strict filesystem protection and the 3 GiB
memory cap remained active. The DocForge backup timer remained active.
Existing release and backup artifacts were retained. No shared configuration
or unrelated service was targeted.

The application rollback exchanges only the four DocForge release directories
after checking the prior artifact hashes and restarts the DocForge API and
worker. Database schema 001–006 remains compatible in both directions. Keep
the existing database, documents and backup policy in place and verify public
behavior after rollback.

```bash
sudo /opt/docforge/releases/stable-efa4adaf029a07b37a921fee09cfb5db88614f2a/rollback.sh
```

### Final production acceptance

The December 12, 2026 follow-ups confirmed that production still runs 2.0.0
from `efa4adaf029a07b37a921fee09cfb5db88614f2a` with schema 001–006.
All 358 entries in the live artifact manifest and all 326 entries in the
retained 1.7.1 manifest matched their SHA-256 checksums. The rollback script
passed its syntax check. The API and worker were running with zero systemd
restarts recorded since activation. Public health reported working database
and storage access. Both units retained strict filesystem protection,
NoNewPrivileges and private temporary directories. The worker retained
PrivateNetwork and its 3 GiB memory, 250% CPU and 512-task limits. The API
retained its 1 GiB memory, 200% CPU and 256-task limits. The backup timer
was active and its last recorded run succeeded.

The deployed revision passed
[release CI](https://github.com/Alexandru2984/docforge/actions/runs/49009687397).
The repository HEAD at the start of acceptance was
`63de86fa88ddb0e2fe8a3be38dedf9dab6358f9b`, a documentation commit that
also passed [CI](https://github.com/Alexandru2984/docforge/actions/runs/49011125214).
The public acceptance documentation passed
[CI](https://github.com/Alexandru2984/docforge/actions/runs/49012416447)
before the authenticated follow-up.
The annotated tag `v2.0.0` points to the exact deployed revision. The
[GitHub Release](https://github.com/Alexandru2984/docforge/releases/tag/v2.0.0)
contains release notes and GitHub's generated source archives.

| Production acceptance check | Result |
| --- | --- |
| Public home page and protected library navigation | Verified in Chromium. The home page rendered and opening the library redirected to the labeled sign-in form. |
| Login, logout, upload, library and PDF viewer | Chromium signed in as the dedicated standard user, uploaded two small synthetic PDFs in the library, opened a document and rendered a PDF.js page. Both downloads matched the uploaded bytes. Browser sign-out revoked the session and restored the sign-in redirect. |
| Editor draft and PDF export | The editor saved a draft and displayed its overlay after a browser reload. The downloaded export retained both source pages and the overlay text, which Poppler extracted on two lines. |
| Multi-source organizer and version restoration | The organizer appended a page from a second PDF. Poppler and pikepdf confirmed the output order, contents and mixed page sizes. Restoring the original created a separate revision with byte-identical content and preserved the lineage. |
| PDF forms and flattening | pikepdf verified the Unicode field value and appearance stream. The flattened PDF retained the same field pixels in Poppler and the visible Unicode value in text extraction. Form widgets were removed. |
| Workflow execution, batch and compression | A saved merge workflow produced the requested page order and appeared in execution history. The browser batch submitted two compressions. Both PDFs retained their original page sizes and searchable text, and the ZIP members matched the individual downloads. |
| PDF-to-DOCX and CSV/XLSX | The DOCX contained editable Unicode WordprocessingML text. Independent CSV and OOXML readers matched the expected headers and cells, including Romanian text. |
| PDF/A conversion and independent validation | The deployed validator passed PDF/A-2b and produced a matching downloadable report. A separate local veraPDF run passed the downloaded file. Poppler confirmed preservation of the page and Unicode text. |
| Document comparison | The downloaded text and visual JSON and HTML reports agreed on one changed page and one removed page across the two input sizes. |
| Authorized downloads, trash and restoration | Downloads from the job and document routes matched. A trashed revision was listed in trash and its download was unavailable until restoration. Restoration preserved the exact bytes. |

An authorized administrator created a manual invitation through the normal
application API for the dedicated synthetic account and signed out. The
acceptance run exercised 14 workflow groups through the production browser
and authenticated API, with eight independent checks of the downloaded
outputs. The results apply to the bounded synthetic fixtures. The document
fidelity limitations and broader isolated regression evidence above still
apply.

The test account was deleted through the application after verification.
Before deletion, the owned records matched the acceptance journal. After
deletion, checks confirmed removal of the account, 18 documents, 13 jobs
including two analysis jobs, one editor draft, one workflow and the
associated sessions. All 28 recorded storage files were absent. Cleanup
also removed the SHA-256-matched cached ZIP, the consumed test invitation
and its matching outbox item. The ordinary audit and security events remain.
Production stayed on 2.0.0 throughout acceptance, with no change to deployed
artifacts, configuration, backups or rollback files.

Optional deferred features remain outside the release gates. These include
server-side signing, qualified trust, universal PDF editing or conversion,
advanced PDF/X, tamper-proof archives, nested editor groups, native apps, PWA
installation and external processing. Resend remains dependent on a
DocForge-specific authorized credential. Manual invitation and reset links
remain supported.

## Historical 1.7.1 stabilization review

Review date: December 12, 2026. Baseline: `75f12ed12b4544d0e2f661130102bdd7ba5fb753`.
Local and remote main matched. The deployed 1.7.0 source was
`b630ba24574b0300c1b5c8cebf55721128f3b2ca`. The
[baseline CI run](https://github.com/Alexandru2984/docforge/actions/runs/48932835595)
completed successfully. The [independent review](independent-review.md) records
the 1.7.0 evidence and original gaps.

This historical review ended with 1.7.1 in production. Its open 2.0 gates
are resolved or qualified in the current review above. The review used source
tracing, independent PDF readers, isolated PostgreSQL and API workflows, and
ordinary scoped production checks. All test accounts and documents were synthetic.

### Job output consistency and database recovery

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

### Authorization regression matrix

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

### Document-output regression matrix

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

### Backup, dependencies, browser and release gates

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

### Release verification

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

#### Lighthouse mobile lab medians

Each route ran three times on the hosted runner. These are laboratory values.

| Route | LCP (ms) | CLS | TBT (ms) | Transferred bytes |
| --- | ---: | ---: | ---: | ---: |
| `/` | 2107 | 0.0008 | 5 | 182471 |
| `/ro` | 2259 | 0.0023 | 1 | 182864 |
| `/tools` | 2422 | 0.0008 | 16 | 183875 |
| `/tools/merge-pdf` | 2419 | 0.0008 | 3 | 183924 |

The local candidate bundle measured 164.7 KiB gzip for initial JavaScript,
11.2 KiB for CSS and 132.4 KiB for the lazy PDF.js chunk.

#### Rollback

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

#### Stable 2.0 decision

1.7.1 is a stabilization release. The dedicated authenticated production
smoke, a deterministic lost-commit-acknowledgment drill, and the remaining
document-fidelity and authorization coverage are open gates for stable 2.0.
