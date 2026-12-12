# DocForge independent engineering review

Reviewed baseline: `f83f8d45aa30f04638e2f6bba7b112b57c7b1e5c` (1.6.0).
The initial local branch and remote `main` matched. GitHub reported success for
[run 48858367400](https://github.com/Alexandru2984/docforge/actions/runs/48858367400)
at that revision. Review period: 2026-12-11–12, Europe/Bucharest.

## Release assessment

DocForge 1.7.0 was deployed as a stabilization release on December 12, 2026.
The release passed its hosted CI and public browser checks. The remaining
document, access-control and recovery scenarios below still matter for 2.0.

## Checklist

- [x] A: Record the repository, CI, migration and production service baseline.
- [x] A: Correct confirmed queue, connection and password-recovery defects.
- [x] B: Run independent document-output checks and record gaps against the catalog.
- [x] C: Verify synthetic backup restoration and measure representative workloads.
- [x] D: Add bilingual public routes, accessibility fixes and supported native edits.
- [x] E: Record final GitHub, sanitizer, static-analysis and cross-browser results.
- [x] F: Activate verified artifacts and verify public production paths in a browser.
- [ ] F: Repeat authenticated production workflows with a dedicated synthetic account.

## Method and findings

Reviewed the Drogon request handlers and authentication paths, PostgreSQL
transactions and migrations, worker process and document adapters, React routes
and PDF.js lifecycle, NGINX and systemd configuration, and backup/recovery scripts.
Stateful checks used a separate PostgreSQL instance and synthetic documents.
Historical results are kept in the original milestone and implementation reports.

| Classification | Evidence and correction |
| --- | --- |
| Data-integrity concern | Concurrent admission could exceed the active-job quota. PostgreSQL now serializes admission for each account. Six concurrent synthetic requests accepted exactly three. |
| Reliability concern | An accepted cancellation could lose to success, and recovered attempts could continue working or consume a newer attempt's one-use input. Finalization checks cancellation, the worker checks the lease and encrypted job input survives eligible retries. Isolated PostgreSQL assertions covered stale attempts, retry and cancellation. |
| Reliability concern | Connection recreation could lose a pool slot. Database work now releases a slot after transaction destruction and preserves it when reconnect fails. Output TTL lookup no longer recursively leases inside the quota transaction. Sustained outage/reconnect under load remains open. |
| Reliability concern | Exceptions escaping worker finalization could unwind past a joinable thread. The heartbeat is scope-bound. Subprocess stdin can no longer block a job before its timeout starts, and exceptions in cancellation checks terminate and reap the child. |
| Data-integrity concern | A rejected replacement password consumed the reset token. Token consumption, password change and browser-session revocation now commit together, with other reset links invalidated. An isolated invitation/reset/login workflow verified the fix. |
| Confirmed defensive security issue | Starting a new enrollment could disable an active TOTP factor. The server now protects active enrollment and validates pending codes against the secret locked for the update. The new synthetic test detected the original behavior and passed after the fix. |
| Confirmed functional defect | Metadata stripping silently left the Info dictionary intact. The stripping operation now removes descriptive metadata while preserving document structures such as attachments. Sanitization uses the same metadata removal alongside its own structure-removal options. |
| Confirmed functional defect | Watermarks could ignore a horizontal angle, overflow small pages and lose opacity during color assignment. The new fixture checks complete extracted text and rendered opacity on a small page. |
| Confirmed functional defect | Redaction used the media box for a selection made against the visible viewport. A rotated, cropped, non-zero-origin fixture checks exact raster dimensions, pixels in and out of the selected area and text verification. Crop and overlay now use the visible box. |
| Confirmed functional defect | Native annotation deletion applied ascending indices after the array had shifted. Multi-delete operates on original indices, in reverse order. Square/text edits update the selected annotation reference. Independent inspection checked identity, rectangle, opacity, appearance stream, Unicode and widget preservation. |
| Confirmed functional defect | Text comparisons shortened lines before comparison and large reports shared a bounded subprocess output buffer. Full lines are compared, and bounded excerpts are read from a report file. The visual report identifies partial coverage and page-size differences. |
| Confirmed functional defect | XLSX inline strings inherited the CSV formula guard and changed literal document text. Inline strings now preserve the value. The regression checks package XML, formula-free cell data and `SOURCE_DATE_EPOCH=0`. |
| Performance concern | The static fallback shifted when the SPA mounted. Static content now stays outside the document flow when React mounts. PDF.js page canvases cancel pending renders and release their backing allocation on unmount. |
| Accessibility issue | Expanded axe tests found an unnamed login password control. Password controls and shared direct form controls now have programmatically linked labels. |
| Usability issue | The Romanian experience lacked matching URLs for landing, help and privacy. Locale follows the public route, and the language toggle preserves the equivalent page. Static no-script navigation and hreflang are tested. |
| Confirmed functional defect | Workflow and batch submissions accepted a destination folder without placing outputs in it. Output registration now resolves the selected folder under the owner's account and reports a clear conflict if it disappears. |
| Confirmed defensive security issue | The root-run backup entry point depended on a writable source checkout. The release installs a root-owned entry point. Backups also compare document paths, sizes and hashes in the dump with archived bytes before publication. |
| Documentation discrepancy | PDF/A and axe are implemented. The current subprocess virtual-address cap is 3 GiB. Historical release records retain their original scope. |

## Document-output regression matrix

| Tools | Evidence and remaining coverage |
| --- | --- |
| Merge, split, extract pages, remove pages, reorder, reverse, rotate, insert blank, odd/even | The isolated API matrix checked output page counts, extracted marker order, blank locations and the selected page rotation. Organizer helper and browser tests cover multi-source and version output. |
| Crop, overlay, watermark, numbering | Crop helper, editor export, visible watermarks and page numbering tested. The redaction fixture covers a rotated CropBox. Full overlay coverage on rotated and mixed-size pages remains open. |
| Compress, target-size compression | Browser compression and download passed. Target-size reporting, text/image comparison and quality at different target sizes remain open. |
| OCR, PDF-to-image, PDF-to-text, images-to-PDF | Independent readers checked extracted text, a 72 DPI image's dimensions, image-to-PDF page count and OCR text on a synthetic English scan. Romanian OCR, multi-image order and pixel fidelity need additional fixtures. |
| Office-to-PDF, PDF-to-DOCX | DOCX test reads editable paragraphs and Romanian Unicode from the package. A DOCX-to-PDF API round trip preserved extracted text. OCR-assisted DOCX, complex tables/columns and the wider Office-to-PDF format matrix remain open. |
| Table extraction, CSV, XLSX | Tests check recognized rows, CSV text handling and XLSX package XML. Scanned and ambiguous layouts require visual review. |
| Metadata edit/removal, sanitization, encrypt, decrypt, signatures | Independent readers checked metadata changes/removal, preservation of attachments under metadata-only stripping, sanitization and encrypted/decrypted PDFs with an authorized synthetic password. Permission and signature fixtures remain open. Signature inspection does not establish certificate trust, revocation or qualification. |
| Redaction | Browser test extracts output text. Independent cropped/rotated synthetic file checks blacked-out and unaffected pixels. Affected pages are rasterized and lose searchable text, annotation interactivity and vector quality. The source remains available. |
| Form inspection, filling, flattening | Tests cover Unicode appearance streams, choices, hierarchy and removal of interactive widgets after flattening. A rotated two-page fixture preserved mixed page sizes, the rotated page rendered, and Poppler extracted the Romanian name and multiline values. Radio-button appearances and complex inherited properties need wider examples. |
| Text and visual comparison | Tests cover text changes, long common prefixes, bounded report entries and a changed visual region. A 41-page fixture detected a page-size change and reported its 40-page visual coverage in JSON and HTML. Full scan and rotation coverage remains open. |
| Native annotation creation, inspection, editing, deletion | Independent inspection covers highlight/free text creation, square editing and multiple deletion with widgets preserved. Square and text-note annotations can be moved, resized and styled in the workspace. Other types are excluded from direct editing. |
| Bookmark editing, attachment extraction, image extraction | Browser bookmark generation, API extraction of a byte-matched attachment and archive integrity for embedded-image extraction passed. Image-extraction fidelity and varied attachment relationships remain open. |
| Blank-page removal, N-up, booklet, repair, linearization | N-up browser and booklet page-count tests passed. The isolated API matrix verified blank-page removal, preservation of extracted markers during repair, and qpdf linearization. Repair of diverse damaged inputs and scan-based blank-page classification remain open. |
| PDF/A conversion and validation | Ghostscript conversion and veraPDF 1.30.4 independently passed for 1b, 2b and 3b on fixtures with embedded fonts and a separate color fixture. Validator unavailability produces an explicit report, and timeout has a separate status. Negative conformance, signed/encrypted input and color-profile edge cases remain open. |
| Technical inspection | Existing independent parsers read metadata and generated annotations. Complete preflight coverage for page boxes, fonts, layers and complex resources remains open. |

## Checks and measurements

- Fresh PostgreSQL schema applied migrations 001–005 in isolation. A fixture
  upgraded from 003 to 005 and preserved document sizes, group identity and
  revision ordering. Lifecycle and subprocess CTest targets passed. The PostgreSQL test reproduced the
  allocator failure during normal static shutdown after assertions passed.
  The existing application mitigation was retained.
- Isolated Chromium suite passed 22 tests. It exercised login/recovery, main
  navigation, editor export/grouping/drafts, public routes, NGINX, compression,
  redaction, organizer, workflow, batch, bookmarks, downloads and trash restore.
  An initial editor failure was traced to the local tool profile denying writes
  in the first scratch directory. The suite passed in task-owned private scratch
  compatible with the existing profile.
- Synthetic tenant checks covered owner-only access to document files, versions,
  drafts, organizer plans, jobs and workflows. The synthetic administrator
  received 404 for another tenant's document and related resources. A document
  API token received 403 on administrator and token-management routes. Missing
  CSRF was rejected.
- Workflow execution retained a queued snapshot after editing its saved
  definition. An isolated batch with one invalid page selection reported a
  partial result and saved the valid output in the selected folder.
- Nine sequential API health checks returned 503 while the isolated PostgreSQL
  instance was stopped. The same API and worker processes recovered when it
  restarted. No production service participated in the interruption.
- The frontend type check, 11 Vitest tests, SEO checks and bundle budget passed.
  The sitemap contains 82 URLs including 74 localized tool pages.
- Synthetic backup drill restored one PDF to a separate database and directory.
  The row's size and SHA-256 matched the extracted PDF, and Poppler opened the
  four-page result. Archive checksums and the new dump-to-storage verifier passed
  on the separate DocForge pre-release backup as well.
- A bounded, ten-test helper workload took 2.79 s wall time, 2.02 s user CPU,
  0.44 s system CPU and 46.2 MiB maximum RSS under GNU time. This is a fixture
  suite, with no inference about production job latency or physical SSD writes.
- In an isolated PostgreSQL fixture with 10,800 documents across 60 synthetic
  accounts, warm query plans used an owner-index bitmap scan. One measured
  50-row list/count took 0.649 ms and one owner quota sum took 0.272 ms,
  each over 180 candidate rows. These measurements exclude application latency.
- LibreOffice conversion and PDF/A-3b validation passed in a transient test
  unit with private networking and the worker's virtual address limit. Its
  runtime was 13.712 s with 100.2 MB peak cgroup memory and no swap.
- A Chromium organizer with 32 synthetic pages had 8 active canvases at
  entry and 20 after scrolling. Canvas backing-size estimates were 639744 and
  1599360 bytes at those points. References retained by the test showed zero
  backing dimensions after the pages left the render window and after route
  navigation. These estimates count RGBA pixels and exclude browser RSS.

Three mobile Lighthouse 12.6.1 runs per route, served from the isolated static
build. Values are medians. CLS before the fallback change is included for a
comparable observation. These are laboratory measurements from a shared host.

| Route | LCP (ms) | CLS before | CLS after | TBT (ms) | Transferred bytes |
| --- | ---: | ---: | ---: | ---: | ---: |
| `/` | 1868 | 0.147 | 0.001 | 231 | 182769 |
| `/ro` | 2011 | 0.177 | 0.002 | 207 | 183162 |
| `/tools` | 2349 | 1.001 | 0.001 | 296 | 184172 |
| `/tools/merge-pdf` | 2354 | 0.613 | 0.001 | 206 | 184222 |

CI budgets use median LCP 2500 ms, CLS 0.10 and 220000 transferred bytes. TBT
warns at 350 ms while runner variance is characterized. JS and CSS gzip budgets
remain enforced. The recorded build transferred approximately 164.5 KiB gzip of
initial JavaScript and 11.7 KiB gzip of CSS. PDF.js is still lazy-loaded.

The release CI collected three mobile runs per route with Lighthouse 12.6.1.
The hosted medians below come from the release run's downloadable reports.

| Route | LCP (ms) | CLS | TBT (ms) | Transferred bytes |
| --- | ---: | ---: | ---: | ---: |
| `/` | 2112 | 0.001 | 12 | 182198 |
| `/ro` | 2265 | 0.002 | 13 | 182591 |
| `/tools` | 2275 | 0.001 | 10 | 183603 |
| `/tools/merge-pdf` | 2423 | 0.001 | 8 | 183651 |

## Dependencies and unresolved checks

The findings below describe 1.7.0. Production now runs the verified 1.7.1
stabilization release. The [release-readiness report](release-readiness.md)
records the deployed commit, the remediation for each finding, the
production evidence and the remaining stable 2.0 gates.

See [third-party components](third-party-components.md) for verified package
versions, Ubuntu backport comparisons and licensing. A native/Python SBOM,
wider advisory review and upstream action provenance review remain open.

- The access-control matrix for every private resource and token scope remains
  incomplete. Production's authenticated smoke tests require a dedicated
  controlled account. Existing production data and credentials remain outside
  the test fixtures.
- ThreadSanitizer, sanitizer coverage for the full backend/worker integration,
  field web performance and comprehensive assistive-technology testing remain
  open.
- Job outputs are still registered individually before finalization. Terminal
  orphan reconciliation and multi-output atomic publication remain open.
  A database commit whose outcome is unknown retains its file for reconciliation.
- Fresh schema creation, a synthetic lineage upgrade and one DB interruption
  drill passed. Long-running contention and concurrent backup restoration
  remain open.
- Signing, qualification, advanced PDF/X and nested editor groups remain
  deferred. Resend requires a DocForge-specific API key and verified sender
  configuration. Manual invitation and reset links continue to operate.
- The release requires no new database migration. Rollback uses retained binary,
  helper, web-root and configuration artifacts as described in
  [deployment](deployment.md). Do not restore production data as part of an
  ordinary application rollback.

## Release record

Release source: `b630ba24574b0300c1b5c8cebf55721128f3b2ca`. It was pushed
to `origin/main` and activated at 06:46 EET on December 12, 2026.
[GitHub Actions run 48896203672](https://github.com/Alexandru2984/docforge/actions/runs/48896203672)
passed the backend, frontend and isolated PostgreSQL/browser jobs. The
pull-request dependency-review job applies on pull requests.

| Verification | Result |
| --- | --- |
| C++ | 14 unit and subprocess checks, plus the isolated PostgreSQL lifecycle test, passed. Scoped clang-tidy analysis passed for subprocess and queue code. The instrumented unit suite passed with AddressSanitizer, UndefinedBehaviorSanitizer and leak detection enabled. |
| Python | 21 helper tests passed, including Ghostscript conversion and independent veraPDF conformance checks, backup content matching and PDF redaction, form and annotation fixtures. |
| Frontend | Type checking, 11 Vitest tests, Vite build, SEO, bundle and Lighthouse budgets passed. The production npm audit reported zero advisories at the time checked. |
| Browser | 22 Chromium tests passed, including axe smoke coverage. Ten representative tests passed in Firefox and another ten passed in WebKit. |
| Production browser | On the public HTTPS domain, Chromium verified seven public routes at a mobile viewport, language switching, canonical and alternate links, no-script navigation, a 404 with noindex, a redirect to the labeled sign-in form and CSP. A public API check confirmed 401 for anonymous document listing. The PDF.js module worker was served as JavaScript. |
| Production services | The active API and worker executables matched the staged binaries. Public and local health verified version 1.7.0, database access and writable storage. The worker retained private networking, NoNewPrivileges and its 3 GiB cgroup memory cap. The database remained on migrations 001–005. |
| Backup | Immediately before deployment, the local release backup passed dump-to-storage verification and archive checksums. The synthetic restore drill independently matched the restored file hash and size against the restored row. |

The production changes were the DocForge binaries, Python helpers, static web
root, OpenAPI assets, its NGINX vhost and the root-owned backup entry point.
NGINX was configuration-tested and reloaded. Service restarts were limited to
the DocForge API and worker. Cloudflare, PostgreSQL, backup retention and
offsite destinations kept their existing configurations. No change or restart
was applied to an unrelated application or service.

### Rollback

The previous binary, helper, web-root and configuration artifacts are
retained alongside the release under
`/opt/docforge/releases/independent-20261212/`. The exchange staging directory
for the release now holds the previous runtime files. The pre-release backup
is retained separately in the DocForge backup area.

To roll back application files, exchange the retained directories with the
live directories and restore the saved DocForge vhost. Run `nginx -t`, reload
NGINX, restart the DocForge API and worker, then check local and public health
and repeat the public browser checks. Keep the root-owned backup entry point
active during an application rollback. The database uses the same schema for
both builds. See [deployment and rollback](deployment.md#rollback).

### Release commits

| Commit | Change |
| --- | --- |
| `c9ca6d6` | Document processing and job recovery |
| `1ce3efc` | Public localization and release checks |
| `c135526` | Independent review baseline |
| `616aba1` | Metadata removal and watermark rendering |
| `88233bf` | Authentication form readability |
| `b2a065c` | Active two-factor enrollment protection |
| `2df5d77` | Portable, enforced verification |
| `b630ba2` | Workflow and batch destination folders |
