# DocForge Implementation Plan

Status date: 2026-12-09. Target: `https://docforge.micutu.com`.

## Environment baseline

- Host: shared Linux VPS, 10 cores, 62 GB RAM, ~83 GB free on `/`.
- Existing production services: NGINX, PostgreSQL 18, Cloudflare Tunnel (locally managed,
  catch-all ingress to `https://127.0.0.1:443`), Docker (not used by DocForge).
- Toolchain: GCC 15.2 (C++23), CMake 4.2, Ninja, Node 24, pnpm 12.
- Backend framework: Drogon 1.9.11 (system install), libpqxx 7.10, OpenSSL 3.5, Argon2id, libmagic.
- Document tooling: qpdf 12.3, Poppler 26.01 (`pdfinfo`, `pdftotext`, `pdftoppm`, `pdfimages`,
  `pdfsig`), Ghostscript 10.06, Tesseract 5.5 (`ron`, `eng`, `osd`), OCRmyPDF 16.13,
  LibreOffice 26.2 headless, img2pdf, pikepdf 10.3, ReportLab, Pillow, ImageMagick.
- Dedicated runtime user and paths: `docforge`, `/var/lib/docforge`, `/etc/docforge`,
  `/opt/docforge`, `/var/www/docforge`, ports 18100 (API) only on loopback.
- Database: dedicated `docforge` database, `docforge_owner` (migrations) and
  `docforge_app` (runtime DML only) roles.

## Architecture

Modular monolith, two processes sharing one core library:

1. `docforge-api` - Drogon HTTP API, sessions, documents, jobs, admin, email queue.
2. `docforge-worker` - bounded PostgreSQL-backed job worker executing external
   document tools with per-job temp directories, timeouts, rlimits and no network.

PostgreSQL is the durable queue (`jobs` table, `FOR UPDATE SKIP LOCKED`). Files live in a
private, sharded filesystem store keyed by UUIDs. The React SPA is served by NGINX; all
document access goes through authenticated API endpoints.

## Milestones / checklist

- [x] Phase 0: environment discovery, dependency and licence review, baseline.
- [x] Phase 1: repository scaffold, build, config, DB migrations, logging, health.
- [x] Phase 2: authentication, sessions, registration/invites, document storage, library.
- [x] Phase 3: durable jobs, worker isolation, cancellation, cleanup, quotas.
- [x] Phase 4: viewer, merge/split/page operations, thumbnails, analysis.
- [x] Phase 5: compression (presets + target size), conversions, text extraction.
- [x] Phase 6: OCR (ron+eng), searchable PDFs, preprocessing options.
- [x] Phase 7: overlay editor (text/image/shapes/ink/signature), watermark, page numbers.
- [x] Phase 8: metadata, encryption, redaction, sanitization, signature inspection/warnings.
- [x] Phase 9: comparison, batch workflows, admin, API tokens, utilities.
- [x] Phase 10: responsive UI, themes, EN/RO i18n, accessibility.
- [x] Phase 11: security audit and regression fixes.
- [x] Phase 12: benchmarks on synthetic fixtures.
- [x] Phase 13: CI, SEO, documentation.
- [x] Phase 14: production deployment, smoke tests, final report.
- [x] Phase 15: advanced imposition/crop/attachments, duplicate, dashboard analytics, UX polish.
- [x] Phase 16: comparison accounting, worker leases, editor drafts, trash/restore, Python tests and PostgreSQL/browser CI.
- [x] Phase 17: public SEO pages and static metadata checks, declarative page organizer job/UI, and owner-scoped document version lineage.

## Resource limits (defaults, DB-configurable)

- Max upload: 100 MiB/file, 250 MiB/request, 20 files/request.
- Per-user storage quota: 2 GiB, per-user active jobs: 3.
- Worker concurrency: 2; job timeout: 300 s; subprocess address space: 1.5 GiB.
- Page limit: 2000; image limit: 50 MP; OCR limit: 200 pages.
- Temporary files: 24 h; temporary outputs: 7 days; library retention: user-controlled.

## Licensing notes

Drogon (MIT), PostgreSQL (PostgreSQL licence), libpqxx (BSD-3), OpenSSL (Apache-2.0),
Argon2 (CC0/Apache-2.0), qpdf (Apache-2.0), Poppler (GPL-2.0+ with tools; used as separate
processes), Ghostscript (AGPL-3.0, separate process; no modification/linking), Tesseract
(Apache-2.0), OCRmyPDF (MPL-2.0, separate process), LibreOffice (MPL-2.0/LGPL, separate
process), pikepdf (MPL-2.0, separate process), ReportLab (BSD), DejaVu fonts (Bitstream
Vera licence), PDF.js (Apache-2.0), React (MIT), Tailwind CSS (MIT), Lucide (ISC).
All external tools are invoked as separate processes; no code is linked against
GPL/AGPL components. MuPDF is not used. Full inventory in `docs/third-party-components.md`.
