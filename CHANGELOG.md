# Changelog

All notable changes to DocForge are recorded here. Versions are product
milestones, not strict semantic-release guarantees until the project selects a
release process.

## Unreleased — Security hardening, smart tools and interactive UX

Requires migration `010_hardening_and_indexes.sql` (in addition to `007–009`
when upgrading from 2.0.0) and the updated NGINX files from `deploy/`.

### Security and reliability

- Hardened all Python document helpers: strict redaction geometry/Unicode checks
  and residual verification (`redact.py`), strict image data URL validation and
  pixel bounds (`overlay.py`, `visualdiff.py`), signature flatten guards and
  metadata encryption (`secure.py`), safe attachment extraction with
  `O_CREAT|O_EXCL|O_NOFOLLOW` and bounded FlateDecode (`attachments.py`),
  DAG/budget guards and CMS certificate inspection (`pdfinspect.py`),
  `-dSAFER` Ghostscript and XML veraPDF validation (`pdfa.py`), hardened
  LibreOffice profiles (`pdf_to_docx.py`, `worker/processors.cc`), and XML/cell
  bounds in `tables.py`.
- Hardened backend C++ API, core and worker: strict UTF-8 validation, BiDi and
  semicolon stripping in filenames, PNG overflow and TIFF dimension guards,
  active-account check and CSRF enforcement on `/auth/totp/verify`, atomic MFA
  session revocation and invite consumption, login password cap and
  email+IP rate limiting, server-side `settings.features` enforcement across
  jobs/workflows/batch/worker, immediate `job_secrets` deletion on terminal
  state, canonical containment checks on extracted tables/attachments,
  sandbox CSP and `nosniff` download headers, durable share-link lockout after
  10 failed attempts, and `ILIKE` escaping with audit `ip`/`detail` fields.
- Added `migrations/010_hardening_and_indexes.sql` (15 missing indexes,
  `share_links` lockout columns, and 16 `NOT VALID` `CHECK` constraints) and
  hardened `scripts/provision-db.sh`, `scripts/migrate.sh`, `scripts/backup.sh`,
  `scripts/verify-backup.py`, `scripts/runtime-sbom.py`, and `deploy/nginx-*.conf`.
- Fixed frontend bugs including double-multiplied admin upload/quota settings,
  freehand `ink` stroke collapse and coordinate bugs in the editor, unvalidated
  image data URLs, hardcoded signature-confirmation bypasses in Bookmarks and
  Annotations, PDF.js memory leaks and missing bundled CMaps/standard fonts/WASM,
  viewer resize/search-highlight/page-tracking issues, compare mobile resize and
  overlay cleanup, workflow raw JSON/order typing, and storage-restricted
  browsers.

### New features

- Added `split_bookmarks`, `split_size`, `scan_cleanup` (auto-contrast,
  grayscale/B&W, border trim, deskew, optional OCR), and `redact_search`
  (automatic bounding-box PII scan for email, IBAN mod-97, Romanian CNP control
  digit, Luhn cards, phone numbers, and custom terms).
- Extended watermarking and page numbering with tiling, underlay, target pages,
  skip-first, mirror-even, color pickers, and Bates formatting; extended table
  export with JSON and Markdown formats.
- Added a zero-upload landing-page PDF inspector dropzone, in-browser watermark,
  page numbers, and metadata inspector/stripper (with image thumbnails and
  drag-and-drop reorder for images-to-PDF).
- Upgraded the PDF viewer (persistent zoom/page, two-page spread, print, search
  match prev/next navigation), editor (color swatches, transparent fill/border
  clear, saved signature vault, inline double-click text editing, layer toggles,
  mobile page controls), comparison view (split-curtain slider and pixel diff
  blend mode), inspection view (security flags, links with suspicious scheme
  warnings, space breakdown chart, CMS certificate details), and command palette.
- Completed EN/RO localization parity across workspace pages and dialogs, added
  a safe offline Service Worker (`sw.js`) for static assets and public pages,
  expanded `sitemap.xml` with reciprocal `xhtml:link` hreflang alternates and
  `<lastmod>`, added `file_handlers` to `manifest.webmanifest`, fixed
  `robots.txt` and Romanian `BreadcrumbList` JSON-LD, removed unused
  `seo-fallback.js`, and added the 3 new tools (40 catalog entries / 88 sitemap
  URLs).

## 2.1.0 — Sharing, in-browser tools and account security

Requires migrations 007–009 and the updated NGINX files from `deploy/`.

- Reject replayed TOTP codes, cap second-factor attempts per pending session
  and per account, expire pending sessions after ten minutes and issue a new
  session once the second factor succeeds.
- Require the password to start 2FA setup and the password plus a code to
  disable it; rate limit password re-verification; revoke API tokens on
  password reset; record client addresses in the audit log; track session
  activity.
- Add single-use 2FA recovery codes and a QR code during setup.
- Cap ZIP bundles at 1 GB and 30 per hour per account, bound the rate limiter's
  memory, treat `%`/`_` literally in library search and return 404/400/409
  instead of 500 for malformed ids, rejected values and duplicate folders.
- Keep users signed in when a confirmation password is wrong.
- Add expiring, revocable share links with optional password, download limit,
  QR code and an anonymous download page (`/s`), behind the `sharing` feature
  flag.
- Run merge, extract, remove, rotate, reverse, reorder, odd/even and
  images-to-PDF in the visitor's browser on the public tool pages.
- Add a getting-started checklist, job completion notifications, keyboard
  shortcuts, a storage quota warning and a password-confirmed account data
  export.
- Rework the mobile layout: bottom navigation, no horizontal overflow, two
  column cards, folder chips, localized security events.
- Publish PNG social previews per language, a web app manifest and icons, and
  send cross-origin opener/resource policies.
- Complete the Romanian translations and test translation parity.
- Upgrade Vitest to 5.1.

## 2.0.0 — Stable document workspace

- Verify job publication when a database acknowledgment is lost and preserve
  unfinished files while reconciliation lacks database evidence.
- Apply administrative settings atomically, protect the last active
  administrator and enforce trash state before permanent deletion.
- Remove active and trashed files on confirmed account deletion.
- Fill inherited PDF choice fields with multiple selections and preserve
  their visible state when flattening.
- Inspect fonts and images inside nested PDF form resources.
- Expand database fault, browser, document-fidelity and sanitizer coverage.
  Record the validator's bundled Java components in the runtime SBOM.

## 1.7.1 — Publication and authorization corrections

- Publish job outputs, their quota usage and the final job status together.
- Recover files tracked by abandoned job attempts.
- Enforce token scopes for folder changes and workflow validation, and honor
  trash state when retrieving job outputs.
- Verify PDF/A conversion preserves the source page count and reject encrypted
  sources before conversion.
- Recognize RTF uploads across libmagic variants and use the correct filename
  extensions for retained legacy Office inputs during conversion.
- Honor inherited AcroForm field properties and generate independent
  appearances for each radio widget.
- Allow direct repair of failed PDF analyses after a signature warning, and
  validate the completed repair before making it available.
- Label viewer pages and navigation controls for assistive technology, and
  support keyboard focus in editor and comparison scroll areas.
- Expand isolated PostgreSQL, authorization, document-output and supply-chain checks.

## 1.7.0 — Stabilization

- Fix concurrent job admission, cancellation and lease checks.
- Preserve usable password-reset links after password validation errors.
- Correct cropped and rotated redaction geometry and long text comparisons.
- Add editing for native square and text-note annotations.
- Complete Romanian public navigation, landing, help and privacy routes.
- Verify archived document content against the database dump before backup publication.
- Expand isolated regression, accessibility and release checks.

## 1.6.0 — 2026-12-11

### Added

- Professional editor multi-selection with Shift/Ctrl, selection rectangle,
  group/ungroup, group move/resize, alignment, distribution, layer ordering,
  locking, visibility, copy/paste, cross-page duplication and rotation.
- Text formatting: bold, italic, underline, line height, background and border;
  image/shape aspect-ratio lock; reusable visual stamp presets.
- Native annotation visual placement preview with drag-to-select on the page,
  retaining numeric coordinate fields for precision.
- Visual comparison page-region detection, tolerance, JSON/HTML reports and
  changed-region summaries; atomic report downloads.
- Technical inspection/preflight page with page boxes, fonts, images, color
  spaces, ICC profiles, transparency, layers, declared standards and JSON export.
- Complete Romanian public tool pages with natural localized content, reciprocal
  hreflang, canonical URLs, localized sitemap and `/ro/tools` routes.
- Build-time static fallback content for public pages, removed immediately by a
  small external script when the SPA starts.
- Route-level lazy loading for authenticated pages, public JS/CSS gzip budgets,
  axe-core accessibility smoke tests and production-like NGINX E2E serving.
- CI installs NGINX, validates static MIME/cache/header behavior and applies all
  migrations in order.

### Fixed

- Production-like CI serves `.mjs` as JavaScript; Ubuntu's default mime map does
  not map it, which previously broke the PDF.js module worker in CI.
- Editor/PDF tests assert document readiness with a bounded poll instead of
  silently proceeding after a fixed delay.

### Changed

- Public initial bundle no longer preloads PDF.js or authenticated editor code.
- Muted/accent/warn color tokens adjusted for WCAG AA contrast; progress bars have
  accessible names.
- Version metadata reports 1.6.0.

### Known limitations

- Editor grouping uses flat group ids rather than nested groups; native annotation
  moving/resizing is still preview-oriented rather than full direct manipulation.
- Visual comparison is bounded low-resolution raster comparison, not semantic or
  forensic equivalence.
- Lighthouse lab budgets are replaced by measured bundle budgets; no Lighthouse
  score is claimed.
- PDF/A, signing/trust, bilingual help/privacy pages and full WCAG certification
  remain separate future work.

## 1.5.0 — 2026-12-11

### Added

- Local PDF-to-DOCX conversion with text-first, best-effort layout and
  OCR-assisted modes; DOCX structure and text are validated independently.
- PDF table extraction from text-based pages with CSV/ZIP and XLSX multi-sheet
  export, minimum row/column filters and previews.
- Ghostscript PDF/A-1b/2b/3b conversion with independent veraPDF validation,
  separate conversion/validation states and downloadable validation reports.
- qpdf structural repair and linearization tools.
- Native annotation creation for highlights, underlines, strikeouts, notes,
  free text, ink, rectangles, lines and stamps, with property controls.
- Native bookmark/outline editor with nested hierarchy, page destinations,
  reordering and validation.
- Ctrl/Cmd+K command palette for tools, sections and authorized documents.
- Library bulk move, tag and ZIP download.
- OCR selected-page support and optional sidecar text export.
- Comparison jobs produce a downloadable JSON report; page summaries remain.
- CI installs veraPDF, validates PDF/A outputs, runs LibreOffice conversion tests,
  and generates an npm SPDX SBOM.

### Changed

- Worker subprocess virtual-address limit raised to 3 GiB so the bounded Java
  validator can run; the systemd cgroup still bounds physical memory.
- PDF/A and conversion tools are exposed with explicit fidelity/validation
  warnings rather than compliance claims.
- Version metadata reports 1.5.0.

### Known limitations

- Layout-preserving PDF→DOCX is best-effort; text-first mode intentionally does
  not reconstruct images or exact positioning.
- Table detection is conservative and requires a text layer for scanned pages.
- Native annotation creation uses numeric page-coordinate controls rather than
  drag-and-drop; unsupported annotation types remain untouched.
- Bilingual Romanian public SEO routes, full editor multi-selection/grouping,
  Lighthouse/axe CI gates and production-like NGINX E2E remain deferred.
- Resend remains unconfigured without a DocForge-specific credential.

## 1.4.0 — 2026-12-11

### Added

- Workflow Studio: owner-scoped saved workflows, templates, validation, ordered
  each/combined steps, execution history, cancellation and bounded operation
  budgets.
- Independent batch processing with per-document results, partial success,
  folder output and ZIP downloads.
- Multi-source page organizer with selection, range selection, undo/redo,
  per-page rotation, duplicate/delete/reverse, custom blank pages, four-side crop
  margins and persistent server-side organizer drafts.
- Stable document version groups with revision names/notes, operation
  attribution, restore-as-new-version, duplicate and configurable retention.
- Hierarchical AcroForm inspection/filling, required/read-only/choice/max-length
  validation, embedded-font appearance generation and form flattening.
- Native annotation inspection and deletion for non-widget annotations.
- Page-level comparison summary, changed-page navigation, visual overlay with
  adjustable opacity and bounded canvas release.
- Optional encrypted rclone offsite backup with staged publication, consistency
  retries, archive validation and administrator-visible status.

### Changed

- Backup script now publishes only verified backups, checks disk space, guards
  against concurrent runs and records status in
  `/var/lib/docforge/backup-status.json`.
- CI applies all migrations in order instead of hard-coding the initial two.
- Version metadata reports 1.4.0.

### Known limitations

- PDF/A conversion/validation remains deferred because no independent validator
  is installed.
- Native annotation creation/moving/property editing remains deferred; deletion
  and inspection are implemented.
- PDF-to-editable-DOCX and spreadsheet table extraction remain deferred.
- Resend remains unconfigured without a DocForge-specific credential.

## 1.3.0 — 2026-12-11

### Added

- Public SEO landing pages for 31 tools with unique copy, FAQs, canonical URLs,
  Open Graph/Twitter metadata and JSON-LD.
- Static post-build HTML generation with a no-script fallback and a generated
  sitemap; private `/app`, auth and API routes stay noindex.
- `npm run check:seo` CI validation for sitemap coverage, metadata, canonical
  URLs, robots directives and JSON-LD.
- Dedicated page organizer (`/app/organize/{id}`) with drag-and-drop reordering,
  duplicate, delete, blank insertion, per-page rotation and crop margins.
- `organize` job backed by shared page-plan validation in the API and worker.
- Owner-scoped document version lineage (`GET /documents/{id}/versions`) and a
  viewer versions panel with open and compare actions.

### Changed

- Version metadata now reports 1.3.0; OpenAPI documents the organizer kind and
  the versions endpoint.
- CI runs the SEO/static-page check after the frontend build.
- Roadmap and implementation report distinguish lineage history from immutable
  snapshots and document remaining deferred features.

## 1.2.0 — 2026-12-10

### Added

- Server-side editor drafts with autosave, explicit save, last-saved status,
  optimistic concurrency, recovery, rename, duplicate and delete.
- Editor draft library (`/app/drafts`) and document-linked draft recovery.
- Trash with restore, permanent deletion, empty-trash, retention expiry and a
  dedicated UI (`/app/trash`).
- Attempt-scoped worker leases, lease-checked heartbeats/finalization and
  source-job output attribution for retry cleanup.
- PostgreSQL migration `002_workspace`.
- Python helper regression tests for comparison, imposition, crop and attachments.
- Isolated PostgreSQL + Playwright E2E CI job.
- Project-scoped daily backup systemd timer with retention.

### Fixed

- Comparison aggregate totals are now computed for the whole document even when
  the returned entry list is truncated, and truncation is reported correctly.
- Trash listing now correctly selects only trashed documents.
- Editor drafts survive reloads and browser restarts without storing payloads in
  localStorage.
- Document default trash path no longer permanently deletes immediately.

## 1.1.0 — 2026-12-10

### Added

- N-up imposition (1–4 columns/rows, A4/Letter/auto, landscape, margins, gaps).
- Saddle-stitch booklet imposition for double-sided printing.
- Uniform margin cropping with page selection.
- Embedded PDF attachment extraction to ZIP.
- One-click document duplication with folder/favorite/tag preservation where set.
- Dashboard: 14-day activity chart, per-format storage breakdown, job status
  metrics from `/api/v1/stats/overview`.
- Library: folder rename/delete controls and duplicate action.
- Editor: duplicate object action and keyboard nudging with arrow keys.
- Administration: editable per-user storage quota and accessible action labels.
- Regression coverage: UI-driven N-up end-to-end test.

### Fixed

- API token scopes were serialized as PostgreSQL array text instead of JSON,
  causing token scope checks to reject valid tokens.
- Document tags were serialized as PostgreSQL array text instead of JSON.
- Dashboard/library pagination LIMIT/OFFSET parameter ordering.
- Earlier MIME/NUL/AppArmor/pagination/shutdown issues documented in
  `docs/security.md`.

### Changed

- Rate limiting now applies only to credential-sensitive authentication routes;
  `/auth/me` and session management no longer share the brute-force bucket.
- Auth pages are marked noindex client-side; `/app/` and API responses are noindex
  at the edge.
- PDF.js upgraded to 6.5.438 for the advisory GHSA-hq66-cqwq-w95j.

## 1.0.0 — 2026-12-09

- Initial production release: accounts, private library, PDF viewer, overlay
  editor, page operations, compression, OCR, conversions, metadata, encryption,
  redaction, signature inspection, forms, comparison, durable jobs, admin, API,
  EN/RO UI, deployment and documentation.
