# DocForge

DocForge is a private, self-hosted document workspace for PDFs, scans and office
files. It combines a professional PDF viewer and overlay editor with page tools,
compression, OCR, conversion, redaction, encryption, signature inspection,
form filling, comparison and a durable processing queue.

Production instance: **https://docforge.micutu.com**

The production release is 2.0.0. Verification results and known limitations
are recorded in the [release-readiness report](docs/release-readiness.md).

![DocForge landing page](docs/screenshots/landing.png)

## Why DocForge

Most online PDF tools ask you to upload private documents to an unknown service.
DocForge runs entirely on a private Linux server: the browser, API, database and
document-processing tools are under your control. Document contents are not sent
to AI providers, analytics services or third-party conversion APIs. Email is used
only for account messages, if configured.

## Features

| Area | Implemented |
| --- | --- |
| Accounts | Registration (open/invite/closed modes), login, email verification, password reset, password change, sessions, account deletion, TOTP two-factor authentication with QR setup and single-use recovery codes, localized security event history, password-confirmed JSON export of all account data |
| Drafts & trash | Server-side editable editor drafts with autosave, optimistic concurrency, recovery, rename/duplicate/delete; document trash with restore, permanent deletion and expiry |
| Documents | Drag-and-drop upload, private library, previews, search, sorting, folders, favorites, tags, quotas, temporary processing, bulk move/tag/download, downloads |
| Viewer | PDF.js rendering, lazy multi-page rendering, thumbnails, outline, text layer, selection, search with highlights, links, zoom, fit width/page, rotation, fullscreen, continuous/single page, password-protected PDFs |
| Editor | Text, images, rectangles, ellipses, lines, highlights, ink, visual signatures, multi-selection, grouping, alignment/distribution, layer ordering, locking, visibility, rotation, aspect lock, text formatting, stamps, copy/paste, undo/redo, keyboard shortcuts, overlay PDF export and persistent drafts |
| In-browser tools | Merge, extract, remove, rotate, reverse, reorder, odd/even split, images-to-PDF (with previews and drag reorder), watermark, page numbers and metadata viewer/stripper run entirely in the visitor's browser (pdf-lib, lazy loaded) on the public tool pages; the landing hero also includes a zero-upload instant PDF inspector |
| Page tools | Merge, split (each page/chunks/ranges/bookmarks/file size), extract, remove, reorder, rotate, reverse, odd/even separation, insert blank pages, N-up imposition, saddle-stitch booklets, margin cropping, attachment extraction, scan cleanup |
| Workflows | Saved, validated multi-step workflows with templates, per-step modes, execution history, cancellation and owner-scoped definitions |
| Batch | Independent processing of up to ten documents with partial success, per-document errors, folder output and ZIP download |
| Page organizer | Multi-source drag-and-drop organizer (`/app/organize/{id}`) with selection, undo/redo, reorder, duplicate, delete, blank insertion, per-page rotation and four-side crop margins; autosaved drafts |
| Versions | Stable version groups, revision numbers/names/notes, operation attribution, restore-as-new-version, duplicate and comparison |
| Public SEO | Bilingual English/Romanian tool landing pages (40 catalog entries / 88 sitemap URLs) with static fallback content, reciprocal hreflang and `xhtml:link` sitemap alternates with `lastmod`, canonical/Open Graph/JSON-LD metadata, safe offline Service Worker (`sw.js`) for static assets and public pages, and noindex for private routes |
| Compression | Lossless optimization, balanced/high/custom presets, image downsampling, JPEG quality, per-file target size, combined target for multiple files |
| Conversion | Images to PDF, PDF to images, PDF to text, office documents to PDF, PDF to editable DOCX (text-first or best-effort layout), PDF table extraction to CSV/XLSX/JSON/Markdown |
| Archival & recovery | Ghostscript PDF/A-2b conversion with independent veraPDF validation and downloadable report, qpdf repair, linearization |
| Bookmarks & preflight | Native outline inspection/editing, native annotation creation/deletion, technical metadata, forms, signatures and page geometry inspection |
| OCR | OCRmyPDF/Tesseract, Romanian + English, searchable PDFs, deskew, auto-rotate, skip/redo/force modes |
| Security tools | Metadata editing/removal, sanitization, AES-256 encryption/decryption, area redaction with automatic bounding-box PII detection (email, IBAN, CNP, card, phone, custom terms) and verification, signature detection and modification warnings |
| Forms & analysis | Hierarchical AcroForm inspection/filling with validation, embedded-font appearance generation, flattening, technical inspection/preflight, native annotation visual creation/inspection/deletion, embedded image/attachment extraction, blank-page removal, visual/text comparison with HTML/JSON reports, document duplication |
| Sharing | Expiring, revocable share links per document with optional password, download limit, QR code and native share sheet; anonymous `/s#token` download page; brute-force limits and owner-side link management |
| Jobs | PostgreSQL-backed durable queue, attempt-scoped worker leases, heartbeats, progress, cancellation, retries after worker loss, source-job output attribution, timeouts, quotas, output ZIP bundles |
| Administration | Users, invitations, jobs, limits, feature flags, storage/queue/email statistics, audit log, security events |
| Workspace | Ctrl/Cmd+K command palette over tools, sections and authorized documents; keyboard shortcuts (`?` lists them); getting-started checklist; job completion toasts, tab badge and optional system notifications; storage quota warning; bulk move/tag/download; mobile bottom navigation and responsive EN/RO interface |
| Platform | REST API with OpenAPI, scoped API tokens, EN/RO interface, light/dark/system theme, installable web app manifest and icons, PNG social previews per language, responsive layout, axe accessibility smoke tests, public bundle budgets and production-like NGINX CI |

### Screenshots

![Dashboard](docs/screenshots/dashboard.png)

| Library | Viewer |
| --- | --- |
| ![Library](docs/screenshots/library.png) | ![Viewer](docs/screenshots/viewer.png) |

![Editor](docs/screenshots/editor.png)

![N-up tool](docs/screenshots/nup.png)

![Administration](docs/screenshots/admin.png)

## Supported formats

- **Input:** PDF, PNG, JPEG, TIFF, WebP, DOCX, DOC, XLSX, XLS, PPTX, PPT, ODT,
  ODS, ODP, TXT, RTF.
- **Output:** PDF, PNG, JPEG, TXT, ZIP.
- **OCR:** Romanian (`ron`) and English (`eng`).

## Architecture

```mermaid
flowchart LR
  U[Browser SPA] -->|HTTPS + Cloudflare| N[NGINX]
  N -->|static| S[React build]
  N -->|/api| A[Drogon API]
  A -->|SQL| P[(PostgreSQL)]
  A -->|private files| F[(/var/lib/docforge)]
  A -->|queued jobs| P
  W[Isolated worker] -->|SKIP LOCKED jobs| P
  W -->|read/write| F
  W -->|subprocess adapters| T[qpdf, Poppler, Ghostscript, Tesseract, OCRmyPDF, LibreOffice, img2pdf, pikepdf, ReportLab]
```

- **API** (`docforge-api`): Drogon HTTP server on loopback, authentication,
  authorization, document lifecycle, job creation, admin endpoints and email
  outbox. It never performs long-running document transformations.
- **Worker** (`docforge-worker`): bounded threads claim jobs with
  `FOR UPDATE SKIP LOCKED`. Each job runs in a private temporary directory with
  subprocess timeouts, address-space/file-size limits, a sanitized environment
  and (on production) a private network namespace.
- **Storage:** private sharded filesystem (`objects/xx/yy/uuid.ext`) outside the
  web root, plus thumbnails. Files are never served directly by NGINX.
- **Database:** dedicated PostgreSQL database with separate owner and runtime
  roles. The runtime role has no DDL rights.
- **Document tools:** mature external processes invoked with fixed argv, never a
  shell. Python helpers (pikepdf/ReportLab/Pillow) implement overlay generation,
  raster redaction, sanitization, encryption and form filling.

See [docs/architecture.md](docs/architecture.md) for details.

## Repository structure

```text
backend/src/core      configuration, DB pool, auth, storage, documents, jobs, mail
backend/src/api       Drogon routes (auth, documents, jobs, admin, public)
backend/src/worker    job runner, subprocess executor, processors
backend/tests         GoogleTest unit tests
frontend/src          React + TypeScript application
frontend/e2e          Playwright end-to-end tests
migrations            versioned PostgreSQL migrations
tools                 isolated Python helpers used by the worker
deploy                systemd units and NGINX configuration
scripts               database provisioning and migration scripts
docs                  architecture, security, operations, testing, reports
```

## Requirements

- Linux with systemd.
- C++23 compiler (GCC 13+ or Clang 16+), CMake 3.25+, Ninja.
- Drogon 1.9.x, libpqxx 7.x, OpenSSL 3.x, libargon2, libmagic.
- PostgreSQL 15+ (18 tested).
- Node.js 22+ for the frontend build.
- qpdf 11+, Poppler utilities (26.x tested), Ghostscript, Tesseract with `ron`
  and `eng` language packs, OCRmyPDF, LibreOffice headless, img2pdf,
  python3-pikepdf, python3-reportlab, python3-pil, zip.
- NGINX and a Cloudflare Tunnel or equivalent TLS reverse proxy for production.

## Local development

```bash
# Backend
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
./build/docforge-tests

# Frontend
cd frontend
npm ci
npm run typecheck
npm test
npm run dev   # proxies /api to 127.0.0.1:18100
```

The API reads configuration from environment variables; see
[`.env.example`](.env.example). For a production-like local instance, create the
database with `scripts/provision-db.sh`, apply `scripts/migrate.sh`, set the
environment and run `docforge-api` / `docforge-worker`.

## Configuration

All settings are environment variables. Secrets belong in a root-owned
environment file, never in Git.

| Variable | Purpose | Default |
| --- | --- | --- |
| `DOCFORGE_ENV` | `production` or development | `production` |
| `DOCFORGE_BIND` / `DOCFORGE_PORT` | API listener | `127.0.0.1:18100` |
| `DOCFORGE_DB_HOST` / `_PORT` / `_NAME` / `_USER` / `_PASSWORD` | PostgreSQL | socket/`docforge`/`docforge` |
| `DOCFORGE_STORAGE_ROOT` / `_TEMP_ROOT` | Private file storage | `/var/lib/docforge` |
| `DOCFORGE_HELPERS_DIR` | Python helper location | `/opt/docforge/helpers` |
| `DOCFORGE_PUBLIC_URL` | Canonical HTTPS origin | `https://docforge.micutu.com` |
| `DOCFORGE_SESSION_SECRET` | ≥32-byte session/CSRF derivation secret | required |
| `DOCFORGE_ENCRYPTION_KEY` | 32-byte base64 master key | required |
| `DOCFORGE_RESEND_API_KEY` | Resend transactional email | optional |
| `DOCFORGE_MAIL_FROM` | Sender for transactional email | `DocForge <no-reply@micutu.com>` |
| `DOCFORGE_WORKER_CONCURRENCY` | Worker threads | `2` |
| `DOCFORGE_JOB_TIMEOUT` | Default job timeout | `300` s |
| `DOCFORGE_WORKER_ID` | Stable worker identifier | generated |

Runtime limits (upload size, quotas, page limits, feature flags, retention) are
stored in the `settings` table and editable from Administration.

## Testing

```bash
# Backend unit tests
cmake --build build -j4
ctest --test-dir build --output-on-failure

# Frontend unit tests
cd frontend && npm test

# End-to-end (against a running instance)
DOCFORGE_E2E_EMAIL=... DOCFORGE_E2E_PASSWORD=... npx playwright test
```

The E2E suite covers public pages, mobile layout, login, two-factor recovery,
upload, PDF viewing, compression, UI-driven redaction with verification, editor
overlay export, in-browser tools, share links and the production-like NGINX
static serving. Social preview PNGs and app icons are rendered from their SVG
sources with `npm run render:images` (uses Playwright's Chromium) and committed.
See [docs/testing.md](docs/testing.md).

## Deployment

DocForge runs as two dedicated systemd services under the unprivileged
`docforge` user, with a dedicated PostgreSQL database and runtime role. NGINX
serves the SPA and proxies only `/api/` and `/health`; Cloudflare terminates
public TLS. Internal ports are not exposed publicly.

The production instance is deployed at **https://docforge.micutu.com**.

See [docs/deployment.md](docs/deployment.md) for the exact runtime layout,
NGINX/Tunnel configuration, certificate handling, rollback and smoke tests.

## Security and privacy

- Argon2id password hashes; HttpOnly/SameSite=Lax session cookies; per-session
  CSRF synchronizer tokens; rate limiting at NGINX and in the API.
- Ownership checks on every document, job, folder, download and output.
- API tokens are scoped and revocable; account/security/admin endpoints are
  browser-session only.
- Private files outside the web root with randomized names and atomic writes.
- Uploads validated by magic bytes, extension/mime allowlist, size, image
  dimension, page and quota limits; filenames sanitized.
- External tools run with fixed argv, timeouts, resource limits, a sanitized
  environment and isolated temporary directories. Production worker uses a
  private network namespace.
- Signed documents trigger explicit warnings before transformation; the original
  is never modified.
- Redaction rasterizes affected pages and verifies optional terms are absent from
  the exported text layer.
- CSP, HSTS, frame denial, referrer policy, cross-origin opener/resource
  policies and no-store caching for private responses.
- Second factor: TOTP codes cannot be replayed, failed attempts lock the
  challenge, recovery codes are hashed and single-use, and sensitive changes
  require recent re-authentication.
- Share links store only a SHA-256 hash of a 256-bit token; the token travels
  in the URL fragment, so it never reaches server logs or referrers.

Known limitations and residual risks are documented in
[docs/security.md](docs/security.md). Report vulnerabilities privately as
described in [SECURITY.md](SECURITY.md).

## Documentation

- [Architecture](docs/architecture.md)
- [Security model and audit](docs/security.md)
- [Deployment](docs/deployment.md)
- [Operations, backups and recovery](docs/operations.md)
- [Testing](docs/testing.md)
- [Performance](docs/performance.md)
- [Third-party components and licensing](docs/third-party-components.md)
- [API specification](docs/openapi.yaml) and [API notes](docs/api.md)
- [Roadmap and known gaps](docs/roadmap.md)
- [Changelog](CHANGELOG.md)
- [Implementation report](docs/implementation-report.md)

For current test evidence, open findings and release status, see the
[independent engineering review](docs/independent-review.md).

## Limits and honest caveats

- Existing PDF text is not directly editable; the editor adds precise overlays.
- Office-to-PDF uses LibreOffice and inherits its layout fidelity limits.
- OCR quality depends on scan quality and language packs.
- Cryptographic signature *trust* and qualified/eIDAS status are not evaluated;
  DocForge reports cryptographic integrity and signer information, not legal
  qualification. Server-side PDF signing is not implemented.
- PDF/A output is only claimed as compliant when veraPDF validates it.
  PDF-to-DOCX is text-first or best-effort layout, not a faithful round trip.
- In-browser tools are limited to 100 MiB per file, 250 MiB in total and
  20 files (50 images); larger work uses the server tools.
- Size targets are best-effort; DocForge reports when a target was not reached.
- Redacted pages become images; this is intentional and destroys their text
  layer, but pristine copies may exist in backups.
- Email delivery requires a Resend API key. Without it, invitation and reset links
  must be shared manually by an administrator.
- Absolute secure deletion cannot be guaranteed on SSDs, filesystems, RAID or
  backups; deleted rows and files are removed from the live system only.

## License

[MIT](LICENSE). It covers the DocForge source code. Third-party components keep their own
licenses, and some of the external document tools use GPL or AGPL terms; see
[docs/third-party-components.md](docs/third-party-components.md).
