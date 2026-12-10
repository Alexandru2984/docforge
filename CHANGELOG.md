# Changelog

All notable changes to DocForge are recorded here. Versions are product
milestones, not strict semantic-release guarantees until the project selects a
release process.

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
