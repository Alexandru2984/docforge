# DocForge implementation report

Date: 2026-12-11. Target: `https://docforge.micutu.com`.

This report records historical implementation milestones through 1.6.
See the [independent engineering review](independent-review.md) for 1.7.0
and the [release-readiness report](release-readiness.md) for current results.

## Implementation summary

DocForge 1.0 is a working, self-hosted document workspace. The released scope
includes a Drogon C++ API, a bounded document worker, PostgreSQL persistence, a
React/TypeScript SPA with PDF.js, a durable job system and production deployment.

### Implemented features

- Accounts: registration modes, invitation-only onboarding, email verification
  tokens, password reset/change, Argon2id, TOTP, recovery via admin links,
  session management, account deletion, scoped API tokens.
- Private document library: drag-and-drop upload, magic-byte validation, quotas,
  folders, tags, favorites, search/sort, thumbnails, temporary processing,
  retention cleanup, downloads through authenticated endpoints.
- PDF viewer: lazy multi-page rendering, text layer/selection, search with
  highlights, thumbnails, outline, safe links, zoom/fit/rotate/fullscreen,
  continuous/single mode, password-protected files.
- Overlay editor: text, images, rectangles, ellipses, lines, highlights, freehand
  ink, visual signatures, selection/move/resize, layers, properties, undo/redo,
  keyboard shortcuts and real PDF export.
- Page operations: merge, split by page/chunk/range, extract, remove, reorder,
  reverse, rotate, odd/even, insert blank pages, N-up imposition, saddle-stitch
  booklets, margin cropping.
- Compression: lossless, balanced, high, custom DPI/quality, per-file target and
  combined multi-file target, with honest `target_met` reporting.
- Conversion: images→PDF, PDF→PNG/JPEG, PDF→text, office/text→PDF through
  LibreOffice, embedded image extraction.
- OCR: OCRmyPDF/Tesseract, Romanian + English, searchable PDFs, deskew,
  auto-rotate, skip/redo/force modes.
- Security/privacy: metadata inspection/edit/removal, sanitization, AES-256
  encryption/decryption, area redaction with post-export term verification,
  signature detection and mandatory confirmation before transformations.
- Forms and analysis: AcroForm inspection/filling, metadata/font inspection,
  embedded attachment extraction, blank-page detection/removal, document
  comparison, side-by-side synchronized viewer, document duplication, 14-day
  dashboard activity and format analytics.
- Jobs: PostgreSQL queue, progress, cancellation, worker-loss recovery, timeouts,
  per-user limits, ZIP bundles, expiry.
- Administration: users, invitations, reset links, job control, limits, features,
  email status, audit log, security events.
- Platform: REST API + OpenAPI, EN/RO UI, light/dark/system themes, responsive
  layout, accessibility-oriented primitives, SEO for public pages.

### Important architectural decisions

- Modular monolith with two processes; no microservices, Redis, MinIO or message
  broker.
- PostgreSQL `FOR UPDATE SKIP LOCKED` queue; files on private local storage behind
  a storage abstraction.
- Expensive parsing/conversion strictly in the worker; API only handles short
  queries and ownership checks.
- qpdf/Poppler/Ghostscript/Tesseract/OCRmyPDF/LibreOffice are separate processes,
  never linked or invoked through a shell. Python helpers (pikepdf/ReportLab/
  Pillow) cover operations that would be unsafe or expensive to reimplement in C++.
- Overlay-based editing instead of pretending to support universal PDF text
  editing.
- Area redaction is rasterization-based so affected pages lose their text layer.
- Synchronous DB access on Drogon loops is used only for fast local queries.
- Production worker runs in a private network namespace with systemd hardening and
  resource limits.

### Major dependencies

Drogon 1.9.11, libpqxx 7.10, PostgreSQL 18, OpenSSL 3.5, Argon2, libmagic, qpdf
12.3, Poppler 26.01, Ghostscript 10.06, Tesseract 5.5, OCRmyPDF 16.13,
LibreOffice 26.2, img2pdf, pikepdf 10.3, ReportLab, Pillow, PDF.js 6.5.438,
React 19, TypeScript, Vite 7, Tailwind 4. Full licences are in
[third-party-components.md](third-party-components.md).

### Advanced utilities and product polish (Phase 15)

- N-up imposition (1–4 columns/rows, A4/Letter/auto, landscape, margins and
  gaps) and saddle-stitch booklet imposition.
- Uniform margin cropping with page selection.
- Embedded attachment extraction to a ZIP archive.
- One-click document duplication, preserving folder/favorite/tags where set.
- Per-user 14-day activity chart, format/storage breakdown and job status metrics.
- Folder rename/delete controls, documented duplicate action.
- Editor object duplication and keyboard nudging.
- Updated admin user quota editing and accessible action labels.

### Deviations from the initial prompt

- C++20/23: built with C++23 on GCC 15; no C++20 fallback was needed in
  production. CI uses GCC 13 and the same standard.
- No Resend key was available. The integration is implemented with a persistent
  outbox; production email is not active. Invitations/reset links are generated by
  admins and shared manually. This is not hidden in the UI.
- No server-side cryptographic signing. Signature **inspection** and modification
  warnings are implemented; visual signatures are clearly visual only.
- PDF/A, booklet/N-up, PDF→Office and form flattening are not implemented and are
  not exposed as working tools.
- "Secure deletion" is not claimed: live files/rows are removed, backups may
  retain copies.
- CI is a build/test workflow, not an auto-deployment pipeline; production
  deployment is manual and documented.

### Limitations

See [roadmap.md](roadmap.md) and [security.md](security.md). Important ones:
dedicated unified page organizer, document version history and reusable
workflows are not implemented yet; existing tools provide visual page
selection/reordering, trash and durable jobs. Form flattening, PDF/A and
annotation editing remain deferred.
signature trust/qualification is out of scope; office conversion inherits
LibreOffice fidelity; OCR is imperfect; redacted pages become images; existing PDF
text is not directly editable; email requires configuration; large-upload parsing
is bounded but not a streaming parser end-to-end.

## 1.2.0 workspace increment

### Confirmed defects and corrections

- The line-comparison helper stopped counting opcodes when the returned entry
  cap was reached. Aggregate totals were incomplete and truncation was
  misreported. Counts now cover the full comparison; only returned entries are
  bounded and `truncated` is exact.
- Job finalization had no attempt ownership. A stale attempt could theoretically
  finalize a newer attempt. Jobs now receive an attempt-scoped `lease_id`;
  heartbeats, success, failure and cancellation are lease-checked.
- Outputs now carry `source_job_id`; an interrupted attempt's outputs are purged
  before a retry, preventing duplicate/orphan output registration.
- Normal document deletion was immediately permanent. It now moves documents to
  an owner-scoped trash with restore, explicit permanent deletion and retention
  cleanup.
- Editor projects existed only in React memory. They now persist as server-side,
  owner-scoped drafts with autosave, optimistic concurrency and recovery.
- The CI workflow only compiled and ran unit tests. It now includes Python helper
  tests and an isolated PostgreSQL + Playwright E2E job, and Playwright no longer
  defaults to the production domain.

### New functionality

- `/app/drafts`: draft library with reopen, rename, duplicate and delete.
- Editor draft autosave, explicit save, saved/unsaved status, last-saved time,
  conflict handling and save-as-copy.
- `/app/trash`: restore, permanent deletion, empty trash and retention notice.
- Migration `002_workspace` applied in production: `editor_drafts`,
  `documents.trashed_at`, `documents.source_job_id`, `jobs.lease_id`, indexes and
  retention settings.
- PostgreSQL-backed lease semantics and source-job output cleanup.
- Python helper regression suite.
- Isolated local E2E configuration; production smoke tests require explicit
  `DOCFORGE_BASE_URL`.
- Project-scoped daily backup timer (`docforge-backup.timer`) with 14-day
  retention, idle scheduling and protected 0700 backup directories.
- CI now runs backend unit tests, Python helper tests, frontend checks/build and
  an isolated PostgreSQL + Playwright E2E job.

## 1.3.0 SEO, organizer and versions

### New functionality

- Public SEO pages for 31 tools (`/tools/<slug>`) with unique titles,
  descriptions, benefits, FAQs, canonical URLs, Open Graph/Twitter metadata and
  JSON-LD (`SoftwareApplication`, `FAQPage`, `BreadcrumbList`).
- A post-build generator creates static per-route HTML with a no-script fallback
  and a sitemap, so metadata is present even without client JavaScript.
- `npm run check:seo` validates sitemap coverage, unique metadata, canonical URLs,
  robots directives, JSON-LD parsing, no-script content and private-route
  exclusion. CI runs it after the production build.
- `organize` job and `/app/organize/{id}`: one ordered declarative plan applies
  drag-and-drop reorder, duplicate, delete, blank insertion, per-page rotation
  and per-page crop margins, producing one output PDF.
- Backend page-plan validation (`core/page_plan`) is used by both the API and the
  worker, with unit coverage for ranges, rotations, blanks and invalid plans.
- `GET /documents/{id}/versions` exposes an owner-scoped lineage of the root
  source and derived documents. The viewer shows versions with open and compare
  actions.
- Private application, authentication and API routes remain noindex; only the
  public landing, tools, help, privacy and tool pages are indexable.

### Limits and honest scope

- Version history is lineage-based. It does not provide immutable snapshots,
  restore-as-new-version, per-version notes or retention policies.
- The organizer caps a plan at 500 output pages and uses uniform millimetre crop
  margins per page; it does not provide arbitrary crop rectangles.
- The organizer produces an unsigned copy. Signed inputs require explicit
  confirmation, as with other structural transformations.
- SEO is static HTML plus client-side hydration; it is not a server-side rendering
  framework.
- Reusable multi-step workflows remain unimplemented.

## 1.4.0 automation, workspace and advanced forms

### New functionality

- Workflow Studio (`/app/workflows`) with templates, owner-scoped CRUD,
  validation, ordered `each`/`combined` steps, execution history and cancellation.
- Durable `workflow` jobs execute all steps under one attempt lease, with bounded
  progress slices, a 30-operation budget and no permanent intermediate files.
- Independent `batch` jobs apply one operation to up to ten documents and return
  per-item success/error details with partial results.
- Multi-source organizer plan validation (up to 20 PDFs), custom blank-page
  dimensions, four-side crop margins, persistent organizer drafts and a rewritten
  UI with selection, undo/redo, touch-friendly controls and keyboard shortcuts.
- Version groups and revision metadata in migration `004_versioning`; restore
  creates a new version, duplicate creates an independent document, and old
  versions beyond the configured retention are moved to trash.
- Hierarchical AcroForm inspection and typed filling with required/read-only,
  choice and maximum-length validation.
- Embedded DejaVu Sans appearance generation for text, multiline, choice,
  checkbox and radio widgets; form flattening renders values into page content and
  preserves non-widget annotations where supported.
- Native annotation inspection in document analysis and deletion of selected
  non-widget annotations; form widgets are rejected and directed to flattening.
- Library bulk operations: move to folder, add tag and download selected
  documents as a single file or ZIP archive.
- Comparison jobs now include page-level text summaries; the compare UI adds
  changed-page navigation and a bounded visual overlay with adjustable opacity.
- OCR supports selected pages and optional sidecar text export.
- Backup staging, consistency checks, disk-space guard, archive validation,
  encrypted rclone offsite copies and administrator status visibility.

### Confirmed defects and corrections

- Workflow editor initially requested an unwrapped workflow response; the API now
  returns `{"workflow": ...}` consistently.
- Organizer helper blank-page dimensions were interpreted as points; the helper
  now converts millimetres to PDF points.
- Form appearance generation previously relied on `NeedAppearances` and lost
  Romanian diacritics; appearances are now generated with an embedded Unicode font.
- Organizer source index selection could mix source documents; the plan now
  records explicit document ids and the worker resolves them to input indexes.
- Version groups were previously inferred only from parent traversal; stable
  group ids and monotonic revision numbers are now stored and migrated.

### Limits and honest scope

- PDF/A conversion was not activated: Ghostscript conversion is available, but no
  independent validator (for example veraPDF) is installed. Conversion success is
  not presented as PDF/A conformance.
- Native annotation creation, moving and property editing are not implemented;
  only inspection and deletion are exposed.
- Workflow intermediate outputs are temporary and are not listed in the library.
- Workflow execution is bounded to 10 steps, 20 selected documents and 30
  operations. Batch is limited to 10 documents.
- Version retention trashes old versions; it is not a tamper-proof archive and
  does not deduplicate storage.
- Table extraction and PDF-to-editable-DOCX remain deferred.
- Comparison page summaries are text-based; visual-only changes require the
  overlay and are not claimed to be pixel-identical analysis.

## 1.5.0 professional conversions and advanced PDF tools

### Added

- Local PDF→DOCX reconstruction with three explicit modes: text-first, LibreOffice
  best-effort layout and OCR-assisted text-first. DOCX packages are validated for
  structure and text; layout fidelity is not claimed.
- Conservative text-table extraction with CSV/ZIP and XLSX multi-sheet export,
  selected pages, minimum row/column filters and previews. Values are written as
  data and formula-like strings are prefixed.
- Ghostscript PDF/A-2b (also 1b/3b) conversion with independent veraPDF 1.30.4
  validation, separate conversion/validation states and downloadable reports.
- qpdf repair and linearization tools with output validation.
- Native annotation creation for highlight, underline, strikeout, text, free text,
  ink, square, line and stamp; coordinate/property validation and signed-document
  warnings.
- Native outline/bookmark editor with nested hierarchy, page destinations,
  reordering, deletion and validated output.
- Ctrl/Cmd+K command palette over tools, navigation and authorized documents.
- Library bulk move, tag and ZIP download; per-document partial semantics remain.
- OCR selected pages and optional sidecar text export.
- Comparison jobs now emit a downloadable JSON report.

### Confirmed defects and corrections

- XLSX generation under the worker's `SOURCE_DATE_EPOCH=0` failed because ZIP
  timestamps were before 1980; entries now use a fixed valid timestamp.
- Table detection initially treated every blank line as a table boundary and
  missed normally spaced tables; single blank lines are retained and two blank
  lines delimit a table.
- PDF/A validation was initially unavailable because the worker's 2 GiB virtual
  address limit prevented the Java validator from starting. The limit is now
  3 GiB (physical memory is still cgroup-bounded) and veraPDF runs with a bounded
  heap/class-space configuration.
- The bookmark helper initially produced a malformed recursive outline; inspection
  and output were corrected and covered by API tests.
- The organizer table/annotation helpers use explicit fixed timestamps and safe
  data representation instead of environment-dependent defaults.

### Limits and honest scope

- Text-first DOCX does not reconstruct images or exact positions. Layout mode can
  duplicate text frames and omit blank pages; it is marked best-effort.
- Table extraction requires a text layer and aligned columns; complex borderless
  layouts are not guaranteed. Scanned tables require OCR.
- PDF/A success is claimed only when veraPDF reports PASS. Conversion warnings are
  retained in the validation report.
- Native annotation creation uses numeric percentage coordinates rather than
  drag-and-drop; unsupported subtypes are preserved and not silently removed.
- Bookmark editing rewrites the PDF and invalidates existing signatures.
- No cryptographic signing, trust-chain/OCSP/CRL validation or eIDAS claim.
- Bilingual Romanian public routes, editor grouping/multi-selection, axe/Lighthouse
  CI gates and production-like NGINX E2E remain deferred.
- Resend remains unconfigured without a DocForge-specific credential.

## 1.6.0 professional editor, bilingual SEO and release quality

### Added

- Editor multi-selection (Ctrl/Shift), selection rectangle, group/ungroup,
  group resize/move, alignment, distribution, layer ordering, locking, hidden
  objects, rotation, aspect lock, copy/paste, cross-page duplication, text
  bold/italic/underline/line-height/background/border and fixed stamp presets.
- Drafts retain group ids, locks, visibility, layer order and new formatting.
- Native annotation creation now includes a drag-to-place page preview while
  keeping numeric precision controls.
- Visual comparison adds changed regions, tolerance, bounded rasterization,
  JSON and HTML reports; comparison jobs emit text, visual JSON and HTML outputs.
- Technical inspection/preflight page exposes page boxes, fonts, images, color
  spaces, ICC profiles, transparency, optional layers, declared standards and a
  downloadable analysis JSON.
- Complete natural Romanian public tool content (37 pages), `/ro/tools` routes,
  reciprocal hreflang, localized sitemap and statically generated fallback content.
- Static public fallback is removed by a small external script when the SPA starts.
- Route-level lazy loading keeps PDF.js/editor/admin code out of the public
  initial bundle; measured gzip budgets are enforced in CI.
- axe-core accessibility smoke tests, production-like NGINX CI serving and a
  `/ro/tools` static route test.
- `docs/roadmap.md` and `docs/milestone-checklist.md` updated with verified and
  deferred 1.6 scope.

### Confirmed defects and corrections

- A global `a { color: inherit }` rule overrode utility text colors on links,
  causing inaccessible accent/button contrast; it was removed and the relevant
  design tokens adjusted for WCAG AA contrast.
- Progress bars lacked accessible names; labels/default names were added.
- Public SEO tool pages duplicated sign-in links; tests now target the primary CTA.
- The seeded XLSX writer used an invalid epoch under the worker's
  `SOURCE_DATE_EPOCH=0`; entries now use a fixed valid ZIP timestamp.
- The static fallback is now real HTML content instead of only a `noscript` block,
  with an external cleanup script to avoid a permanent duplicate page.
- Romanian pages initially exposed untranslated template keys; all template keys
  and localized routing were corrected.

### Performance observations

- Public initial JS: **163.5 KiB gzip**, CSS **11.1 KiB gzip**; PDF.js is a lazy
  chunk (**132.4 KiB gzip**). These are enforced gzip budgets, not Lighthouse
  scores.
- Authenticated editor/viewer/admin pages are route-split; the public landing
  document no longer preloads PDF.js.
- Visual comparison renders at 72 DPI with a 40-page/3-megapixel bound.

### Limits and honest scope

- Editor grouping is flat, not nested; group resizing is implemented for selected
  groups but not a separate group object.
- Native annotation direct move/resize/property editing remains a visual placement
  preview plus numeric precision fields, not full direct manipulation.
- Visual comparison is bounded low-resolution raster analysis, not semantic or
  forensic equivalence.
- Lighthouse lab metrics (LCP/CLS/TBT) are not automated; only measured bundle
  budgets and axe smoke checks are claimed.
- Romanian root/help/privacy pages remain English routes; only tool pages are
  fully localized.
- PDF/A validation, signing/trust, shared rate limiting, Resend and ClamAV remain
  as documented external/deferred items.

## Testing

### Executed

- Backend unit tests: **12/12 passed**.
- Frontend unit tests: **11/11 passed**.
- Python helper tests: **15/15 passed**.
- Playwright E2E against the production URL with synthetic fixtures: **20/20
  passed** (public desktop/mobile/tool-page SEO, login, upload, analysis, viewer,
  compress, editor export, redaction UI + verification, N-up UI, persistent
  editor draft recovery, trash/restore, organizer batch, version lineage,
  Workflow Studio, independent batch, command palette, bookmark editor,
  accessibility smoke, multi-object editor grouping/drafts and NGINX static
  serving, navigation, cleanup). The suite logs in once via a shared storage state
  to avoid rate-limit pressure.
- SEO/static build check: **passed** for 79 sitemap URLs and 74 localized tool pages
  (canonical, robots, Open Graph, JSON-LD, no-script fallback, private-route
  exclusion).
- Backup restore drill: latest verified backup restored into an isolated database,
  migrations 003–005 applied successfully, and storage archive extracted without
  touching production data.
- Manual API/functional matrix: merge, split, page operations, insert blank,
  odd/even, compression, OCR, office conversion, metadata, encryption/decryption,
  redaction, form fill, comparison, image extraction, blank removal, signatures,
  TOTP, invitation registration, API tokens, password reset links, account
  deletion, password-protected viewer.
- Sanitizers: ASan/UBSan worker run; one libpqxx static-destruction issue at exit,
  mitigated by `_exit(0)` after clean shutdown. No DocForge memory errors.
- Backup/restore verification: database dump restored into an isolated
  `docforge_restore_test` database; user/settings counts verified; test database
  dropped.
- Dependency audit: `npm audit --omit=dev` reports **0 vulnerabilities** after
  upgrading PDF.js from 5.7 to 6.5.438 to address GHSA-hq66-cqwq-w95j.

### CI

GitHub Actions runs backend build/unit tests, Python helper tests, frontend
typecheck/test/build, the SEO/static-page check, and an isolated PostgreSQL +
Playwright E2E job on Ubuntu 24.04. The backend builds pinned libpqxx 7.10.0 and
Drogon 1.9.11 from source with MySQL/SQLite/Redis disabled, matching production.
The first runs exposed missing JsonCpp/MySQL/Brotli dependencies and the
distribution's older libpqxx API; those were corrected. Final verified run for 1.5
was **48843510986**.

The first 1.6 run (**48854877457**) failed in the E2E job: Ubuntu's NGINX
`mime.types` does not map `.mjs`, so the PDF.js module worker was served as
`application/octet-stream` and document rendering failed. The CI config now adds
explicit `application/javascript mjs` mapping; `deploy/nginx-ci.conf` was retested
with a simulated legacy mime map, and all 20 Playwright tests passed locally.
Final 1.6 run **48857110039** is green for backend build/tests, frontend
checks/build and the isolated PostgreSQL + Playwright E2E job.

### Not executed

- Production load/soak testing (intentionally avoided).
- Real certificate chain/trust/revocation validation.
- Broad malicious-PDF corpus/fuzzing.
- Full manual accessibility and assistive-technology coverage. The 1.6 cycle
  executed automated axe-core smoke checks as listed above.

## Security

- Threat model and controls: [security.md](security.md).
- Auth: Argon2id, hashed session/CSRF/API/email tokens, HttpOnly cookies,
  SameSite=Lax, Origin checks, rate limits, TOTP, session revocation.
- Authorization: owner-scoped document/job/folder queries; admin role deliberately
  cannot browse document contents; API tokens cannot access account/admin routes.
- Uploads: magic-byte allowlist, filename sanitization, random storage keys,
  quotas, image/page/size limits, private storage.
- Processing: isolated worker, private network namespace, no shell, fixed argv,
  timeouts, rlimits, sanitized environment, private job directories.
- Signatures: detection and explicit confirmation; original never modified.
- Redaction: rasterization + text-layer destruction + metadata sanitization +
  optional term verification.
- Fixed findings during development are listed in [security.md](security.md):
  pagination SQL bug, JSON NUL in signature fields, worker capture lifetime,
  extension handling, AppArmor storage denial, libpqxx shutdown, encrypted output
  analysis, redaction pointer interception, encrypted viewer, temporary TTL.
- Residual risks: parser vulnerabilities, signature trust not evaluated, no
  malware scanning, in-process rate limiting, backup retention, imperfect OCR,
  no absolute secure deletion.

## Performance

Measured on the production host with synthetic fixtures (not a load test):

| Operation | Result |
| --- | --- |
| Merge 2×100 pages | 0.327 s |
| Compress 100-page 98 KB PDF (balanced) | ~1 s, 62,283 bytes |
| OCR 1-page image (ron+eng) | 3.638 s |
| List API (30 rows) | 8.8–9.6 ms |
| Worker memory peak | ~137 MB during benchmark; ~90 MB after clean restart |
| API memory peak | ~74 MB |

Historical limits at the time of this measurement: 2 worker threads, 300 s
default job timeout, 2 GiB subprocess address
space, 1 GiB file size, 3 GiB worker cgroup. Full methodology and caveats:
[performance.md](performance.md).

## Deployment

- Public URL: **https://docforge.micutu.com** — HTTPS verified, HTTP/2 via
  Cloudflare; deployed version **1.6.0**.
- API: `docforge-api.service`, `127.0.0.1:18100`, healthy.
- Worker: `docforge-worker.service`, private network namespace, active.
- Database: `docforge`, roles `docforge_owner` (migrations) and `docforge`
  (runtime DML only, peer auth).
- Storage: `/var/lib/docforge` (private), SPA: `/var/www/docforge`.
- Config: `/etc/docforge/docforge.env` (0640 root:docforge); migration password in
  `/etc/docforge/migrate.env` (0600 root); initial admin password in
  `/etc/docforge/initial-admin.txt` (0600 root; delete after transfer).
- NGINX: `/etc/nginx/sites-available/docforge.micutu.com`, security snippet,
  DocForge rate-limit zone and the `$docforge_robots` map. `try_files $uri
  $uri.html $uri/ /index.html` serves static tool pages without a trailing-slash
  redirect. `nginx -t` passed and NGINX was reloaded, not restarted.
- SEO: 31 tool landing pages, 35 sitemap URLs, canonical/Open Graph/JSON-LD,
  public pages `index, follow`; `/app`, auth and API responses `noindex`.
- Cloudflare: no tunnel/DNS change was required; the existing locally managed
  catch-all tunnel routes the hostname to NGINX. No unrelated route was modified.
- TLS: Let's Encrypt certificate for `docforge.micutu.com`, expires 2027-03-09,
  automatic renewal.
- Email: Resend integration implemented but **not configured** (no authorized
  DocForge key). Admin UI shows this state; invite/reset links are manual.
- Health checks: `/health` returns database/storage ok; login, upload, viewer,
  editor draft recovery, trash/restore, organizer batch processing, version
  lineage and processing jobs were smoke-tested.
- Migrations `003_workflows`, `004_versioning` and `005_organizer_drafts` were
  applied to production. Version 1.5 introduced no new database migration.
- veraPDF 1.30.4 is installed project-scoped at `/opt/docforge/verapdf`; production
  PDF/A validation passed for a synthetic fixture. LibreOffice is used locally for
  DOCX reconstruction.
- Production synthetic documents, workflows, jobs, drafts, trash and test
  sessions were removed after verification; only the administrator account
  remains. Final state: `documents=0`, `workflows=0`, `jobs=0`, `sessions=0`,
  `users=1`. Version 1.6 editor, annotation, comparison and NGINX verification
  artifacts were also removed.
- A verified local backup was created before the migration and uploaded to the
  encrypted `gdrive-vps-crypt:docforge` prefix.
- Project-scoped backup timer installed and a backup/restore verification was
  performed.
- Rollback: restore previous binaries/static files and matching DB backup; revert
  the scoped NGINX files and reload. Full procedure in
  [deployment.md](deployment.md).

## Production infrastructure protection

Created outside `/home/micu/docforge`:

- OS user `docforge` (system, nologin, dedicated home).
- `/opt/docforge` (binaries/helpers/OpenAPI/migration), `/var/lib/docforge`,
  `/var/www/docforge`, `/etc/docforge`, `/var/backups/docforge`.
- Database `docforge` and dedicated roles.
- `docforge-api.service`, `docforge-worker.service`.
- NGINX vhost/snippet/limit zone and Let's Encrypt certificate.
- AppArmor local rules for `/var/lib/docforge/**` under the existing qpdf and gs
  profiles only.
- Project-scoped backup script/runtime directory and daily backup timer.

System packages installed specifically for DocForge:
`ninja-build qpdf poppler-utils libargon2-dev img2pdf ocrmypdf python3-pikepdf
python3-reportlab python3-pil imagemagick libmagic-dev libreoffice-writer
libreoffice-calc libreoffice-impress`. No distribution upgrade, global package
upgrade, reboot, SSH/firewall/global Docker change, PostgreSQL restart, tunnel
replacement or unrelated NGINX edit was performed. Other applications were not
intentionally modified. NGINX was validated and reloaded; PostgreSQL, Docker and
cloudflared remained active. Absolute knowledge of unrelated background activity
on a shared VPS is not claimed.

## Git

- Repository: `https://github.com/Alexandru2984/docforge`
- Branch: `main`
- Code commits before this report: `dbc203b` (backend/worker), `c859ec1`
  (frontend), `236dbfd` (deployment/docs), `0af0f0b`, `6fe3026`, `2e9b2e0`,
  `fa64c89`, `4a3fcf8` (CI build/dependency fixes), `a4f95ea` (API token scope
  and tag serialization), `3cf8a65` (imposition/crop/attachments/stats),
  `a8a4891` (dashboard/library/editor polish), `e5ffc8f` (admin quota UI),
  `c036f39` (drafts/trash/leases), `253d16c` (CI coverage), `1bb7023`, `2df0a80`,
  `6895cf6`, `3417dce`, `36cd98a`, `7176598` (SEO, organizer, versions),
  `d662d1d`, `c58109d` (backup reliability), `82ebb41` (workflows/batch/versions),
  `f3e6662` (organizer/forms/comparison), `e6adc49` (1.4 documentation),
  `48fc135` (verification results), `224d5ed` (bulk library operations) and
  `ed31219` (1.5 conversions/PDF-A/annotations/bookmarks). The report was first
  committed as `04d0e58`; later documentation-only commits are visible in the
  repository history.
- Push status: pushed to `origin/main`.
- Working tree: clean at final code verification; production test data,
  workflows and test sessions were removed after the last E2E run.
- No LLM/agent attribution was added to commits, code, README or authorship.

## User actions still required

1. Read `/etc/docforge/initial-admin.txt` as root, store the admin password in a
   password manager, then delete the file.
2. Obtain and configure a DocForge-specific Resend API key in
   `/etc/docforge/docforge.env` if email verification/reset delivery is required;
   restart both services and test with a synthetic address.
3. Review the retention and quota settings in Administration before inviting real
   users.
4. If automatic backups are desired, enable a project-scoped timer for
   `scripts/backup.sh` and monitor disk usage.
