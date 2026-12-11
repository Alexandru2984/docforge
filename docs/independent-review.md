# DocForge independent engineering review

Reviewed baseline: `f83f8d45aa30f04638e2f6bba7b112b57c7b1e5c` (1.6.0).
The initial local branch and remote `main` matched. GitHub reported success for
[run 48858367400](https://github.com/Alexandru2984/docforge/actions/runs/48858367400)
at that revision. Review period: 2026-12-11–12, Europe/Bucharest.

## Release assessment

1.7.0 is a stabilization release. The evidence below leaves several document,
access-control and recovery scenarios open. A 2.0 release is premature.

## Checklist

- [x] A: Record the repository, CI, migration and production service baseline.
- [x] A: Correct confirmed queue, connection and password-recovery defects.
- [x] B: Run independent document-output checks and record gaps against the catalog.
- [x] C: Verify synthetic backup restoration and measure representative workloads.
- [x] D: Add bilingual public routes, accessibility fixes and supported native edits.
- [ ] E: Record final GitHub, sanitizer, static-analysis and cross-browser results.
- [ ] F: Activate verified artifacts and verify production in a browser.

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
| Form inspection, filling, flattening | Tests cover Unicode appearance streams, choices, hierarchy and removal of interactive widgets after flattening. Independent visual checks for rotated pages, multiline fields, radio buttons and inherited properties remain open. |
| Text and visual comparison | Tests cover text changes, long common prefixes, bounded report entries and a changed visual region. Full PDF comparison fixture coverage, including all page geometries and scan cases, remains open. |
| Native annotation creation, inspection, editing, deletion | Independent inspection covers highlight/free text creation, square editing and multiple deletion with widgets preserved. Square and text-note annotations can be moved, resized and styled in the workspace. Other types are excluded from direct editing. |
| Bookmark editing, attachment extraction, image extraction | Browser bookmark generation, API extraction of a byte-matched attachment and archive integrity for embedded-image extraction passed. Image-extraction fidelity and varied attachment relationships remain open. |
| Blank-page removal, N-up, booklet, repair, linearization | N-up browser and booklet page-count tests passed. The isolated API matrix verified blank-page removal, preservation of extracted markers during repair, and qpdf linearization. Repair of diverse damaged inputs and scan-based blank-page classification remain open. |
| PDF/A conversion and validation | Ghostscript conversion and veraPDF 1.30.4 independently passed for a small synthetic document in 1b, 2b and 3b. Validator unavailability produces an explicit report, and timeout has a separate status. Negative conformance, signed/encrypted input and color-profile edge cases remain open. |
| Technical inspection | Existing independent parsers read metadata and generated annotations. Complete preflight coverage for page boxes, fonts, layers and complex resources remains open. |

## Checks and measurements

- Fresh PostgreSQL schema applied migrations 001–005 in isolation. A fixture upgraded from 003 to 005 and preserved document sizes, group identity and revision ordering. Lifecycle
  and subprocess CTest targets passed. The PostgreSQL test reproduced the
  allocator failure during normal static shutdown after assertions passed.
  The existing application mitigation was retained.
- Isolated Chromium suite passed 22 tests. It exercised login/recovery, main
  navigation, editor export/grouping/drafts, public routes, NGINX, compression,
  redaction, organizer, workflow, batch, bookmarks, downloads and trash restore.
  An initial editor failure was traced to the local tool profile denying writes
  in the first scratch directory. The suite passed in task-owned private scratch
  compatible with the existing profile.
- Synthetic tenant checks covered owner-only access to document files, versions,
  drafts, organizer plans, jobs and workflows. A synthetic administrator could
  not read another tenant's private data, and a document API token could not
  access administrator or token-management routes. Missing CSRF was rejected.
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

## Dependencies and unresolved checks

See [third-party components](third-party-components.md) for verified package
versions, Ubuntu backport comparisons and licensing. A native/Python SBOM,
wider advisory review and upstream action provenance review remain open.

- The access-control matrix for every private resource and token scope remains
  incomplete. Production's authenticated smoke tests require a dedicated
  controlled account. Existing production data and credentials remain outside
  the test fixtures.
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

The pre-release backup was prepared and verified locally. Final Git commits,
GitHub Actions evidence, deployed state and public browser observations are
recorded in the release follow-up.
