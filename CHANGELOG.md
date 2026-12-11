# Changelog

All notable changes to DocForge are recorded here. Versions are product
milestones, not strict semantic-release guarantees until the project selects a
release process.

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
