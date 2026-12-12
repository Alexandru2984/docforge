# Testing

## Independent stabilization coverage

See the [release-readiness report](release-readiness.md) for current results. The
isolated CI workflow runs PostgreSQL lifecycle tests, the headless browser suite,
scoped C++ analysis and instrumentation, and mobile Lighthouse measurements.
The PostgreSQL suite uses a migrated test database and interrupts only its own
synthetic connection. The authorization test creates two invited test users and
requires a loopback deployment with a synthetic administrator.

The hosted lifecycle suite runs through `tests/postgres-publication-faults.py`.
This test-only Unix socket fixture observes PostgreSQL's commit completion
before dropping the reply, stops another attempt before it sends its commit,
and interrupts a separate reconciliation connection. Run it locally with a
private PostgreSQL socket and the isolated test DSN. The browser suite uses
instrumented API and worker builds, alongside the dedicated C++ leak and
concurrency checks.

For 2.0, the nested resource regression runs on Ubuntu 24.04's pikepdf 8.7.1
in CI and was also run with pikepdf 10.3.0 on the build host. The fixtures
use independent PDF readers for geometry, text, page size and conformance
checks. Production authenticated smoke requires an invitation for a dedicated
synthetic account.

## Historical results (2026-12-11)

Environment: production-like Linux VPS, GCC 15.2, Drogon 1.9.11, PostgreSQL 18,
Node 24, Chromium 159 via Playwright 1.65.

### Backend unit tests

```bash
cmake --build build -j4
./build/docforge-tests
```

Result: **12/12 passed** in 23 ms. Coverage:

- page selection parsing (`1-3,7`, `z`, reversed lists, out-of-range rejection);
- filename sanitization and Romanian diacritics;
- base64 and AES-256-GCM round-trip, tamper detection;
- UUID and SHA-256;
- libmagic-based PDF/PNG/text detection;
- PostgreSQL timestamp conversion;
- ZIP writer validated with `unzip -t`;
- organizer page-plan parsing, duplicate/blank ordering, rotation normalization,
  multi-source indexes, custom blank dimensions, four-side crop margins and
  invalid source/rotation/crop rejection;
- workflow plan simulation, each/combined modes, operation bounds and rejection
  of unsupported or secret-bearing steps.

### Frontend unit tests

```bash
cd frontend
npm test
```

Result: **11/11 passed** (formatting, clamping, page-spec normalization, SEO
catalog coverage, workflow templates/defaults and nested parameter helpers).

### Python document-helper tests

```bash
python3 -m unittest discover -s tests/python -v
```

Result: **15/15 passed** (text-diff totals/truncation, N-up, booklet, crop,
attachment extraction, organizer multi-source ordering/duplicates/blanks/
rotation/crop, form fill validation, Unicode appearance generation, flattening,
native annotation creation, DOCX reconstruction, table CSV/XLSX export, PDF/A
conversion + veraPDF validation and invalid-plan rejection).

### End-to-end (production URL, synthetic data)

```bash
cd frontend
DOCFORGE_E2E_EMAIL=... DOCFORGE_E2E_PASSWORD=... npx playwright test
```

Result: **20/20 passed** (shared authenticated storage state avoids repeated
login rate-limit pressure):

1. public landing and tools pages render; console errors limited to blocked
   Cloudflare-injected analytics/challenge scripts (CSP deliberately blocks them);
2. mobile landing has no horizontal overflow at 390×844;
3. login, multipart upload, analysis, PDF.js canvas, compression job and download;
4. authenticated navigation across dashboard, library, tools, jobs, settings,
   security and admin with no page errors;
5. editor: place text overlay through the UI, export, verify job success/download;
6. compression through the tool UI;
7. redaction through the tool UI: draw an area, submit verification term, confirm
   the exported PDF text layer no longer contains `SECRET-REDACT`;
8. N-up imposition through the tool UI, including output download;
9. editor autosave → reload/recover draft → drafts page → trash → restore →
   permanent deletion;
10. public tool page exposes indexable canonical, robots and JSON-LD metadata;
11. unknown tool slugs are noindex;
12. organizer UI applies duplicate, rotate, delete and blank insertion in one
    job, verifies the five-page output and the viewer version lineage;
13. Workflow Studio creates/saves a workflow, selects documents, runs it and
    verifies step results;
14. batch UI processes independent documents and shows batch results;
15. command palette opens tools/sections;
16. bookmark editor writes a validated outline;
17-18. axe-core public and authenticated accessibility smoke;
19. production-like NGINX static routes, MIME, headers and API proxy;
20. editor group/align/lock and draft persistence.

### Manual functional matrix

| Operation | Result |
| --- | --- |
| Upload PDF/PNG/JPEG/DOCX | passed |
| Analysis: pages, metadata, forms, signatures, encryption | passed |
| Merge (2×100 pages) | passed, 200 pages |
| Split each page / ranges | passed |
| Extract, remove, reorder, reverse, rotate | passed |
| Insert blank, odd/even separation | passed |
| N-up (2×2 A4 landscape) | passed, 4 pages → 1 sheet |
| Saddle-stitch booklet | passed, 4 pages → 2 sides |
| Margin cropping | passed, CropBox reduced |
| Attachment extraction | passed (1 embedded file) |
| Document duplication | passed, copied bytes/metadata |
| Compression balanced/custom/target | passed (targets best-effort) |
| Images → PDF, PDF → images, PDF → text | passed |
| Office (DOCX) → PDF | passed via LibreOffice |
| OCR Romanian+English | passed, searchable text extracted |
| Watermark, page numbers | passed |
| Metadata edit/strip, sanitize | passed |
| AES-256 encrypt/decrypt | passed |
| Area redaction with verification | passed |
| Embedded image extraction | passed |
| Blank-page removal | passed |
| Form inspection/filling | passed via pikepdf |
| Compare text diff | passed |
| Dashboard 14-day analytics and format breakdown | passed via authenticated UI |
| Editor draft autosave/recovery/rename/duplicate/delete | passed |
| Trash move/restore/permanent delete | passed |
| Lease-scoped job finalization | passed in production job smoke tests |
| Page organizer (duplicate/rotate/delete/blank) | passed via UI, 4 → 5 pages |
| Version lineage and compare link | passed via viewer after organizer output |
| Workflow CRUD, validation and ordered execution | passed via API and Workflow Studio UI |
| Batch partial results and per-document errors | passed via API/UI |
| Organizer multi-source, four-side crop, custom blank | passed via API and Python helper |
| Form fill validation, Unicode appearances, flattening | passed via helper and API |
| Native annotation inspection/deletion | passed via analysis and helper |
| Visual comparison summary and overlay | passed in UI; page summary from comparison job |
| Signature detection + warning + confirmed transform | passed with self-signed fixture |
| Password-protected PDF viewer | passed through PDF.js password dialog |
| TOTP setup/enable/login/disable | passed |
| Invitation registration and self-deletion | passed |
| API token create/use/revoke | passed |
| Account password change, sessions, reset links | passed |
| Cleanup of test data | passed |

### SEO/static build checks

```bash
cd frontend
npm run build
npm run check:seo
```

Result: **passed** for 79 sitemap URLs (74 localized tool pages), with unique titles and
descriptions, correct canonical URLs, `index, follow` robots, parseable JSON-LD,
no-script fallbacks, no private routes and a complete sitemap. The production
domain was also checked with `curl`: `/tools/merge-pdf` returns the static page
directly (no trailing-slash redirect), `/sitemap.xml` is public, and `/app`,
`/login`, `/register` and API responses carry noindex directives, including
after the `try_files` internal redirect to `/index.html`.

CI run **48843510986** was green for 1.5. The first 1.6 run (**48854877457**)
exposed that Ubuntu's NGINX mime map lacks `.mjs`, breaking the PDF.js module
worker; the CI config now maps it to `application/javascript`, verified against a
simulated legacy mime map. Final 1.6 run **48857110039** is green for backend,
frontend and the isolated PostgreSQL + Playwright E2E jobs, including
PDF/A/veraPDF and LibreOffice conversion tests.

### Sanitizers

A `build-asan` worker with AddressSanitizer + UndefinedBehaviorSanitizer was run.
It found a libpqxx 7.10 static-destruction double free at process exit, not in
DocForge code. Normal shutdown now flushes work and calls `_exit(0)`, eliminating
the misleading core dump. No DocForge memory errors were reported.

### Not run in this environment

- Load/stress testing against production (intentionally not performed).
- External certificate trust/revocation validation (signature trust is explicitly
  out of scope in this release).
- LibreOffice macro/exploit corpus beyond normal synthetic files.

## Test strategy going forward

- Add fixtures for malformed PDFs, huge page counts, rotated/mixed-size pages,
  encrypted files, signatures and forms.
- Keep backend integration tests against the ephemeral PostgreSQL service in CI.
- Add Playwright tests for job cancellation, password reset, TOTP and admin
  mutations.
- Keep a small set of synthetic documents in `frontend/e2e/fixtures`; never commit
  real documents or personal data.
- Run `npm audit` and dependency review on every change.
- Re-run ASan/UBSan after changes to subprocess or parser code.
- Do not treat the absence of findings as proof of zero vulnerabilities.

## Useful commands

```bash
# Backend sanitizer build
cmake -S . -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -O1'
cmake --build build-asan -j4

# Frontend type check and build
cd frontend && npm run typecheck && npm run build

# E2E
cd frontend
DOCFORGE_E2E_EMAIL=... DOCFORGE_E2E_PASSWORD=... npx playwright test
```
