# Roadmap and known gaps

## Implemented through 1.4

- Private account system, invitations, TOTP, sessions, API tokens.
- Document library, temporary processing, quotas, folders, tags, favorites.
- PDF.js viewer with text layer, search, outline, links, password support.
- Overlay editor with text, images, shapes, ink, highlights, visual signatures,
  object duplication/nudging and persistent server-side drafts.
- Page operations, compression (including target size), OCR, conversion,
  metadata/font inspection, encryption, redaction, signature inspection, forms,
  comparison, N-up/booklet imposition, cropping and attachment extraction.
- Saved workflows with validated ordered steps, each/combined modes, templates,
  execution history, cancellation and a bounded operation budget.
- Independent batch processing with partial success, per-document errors and
  folder output.
- Multi-source page organizer with selection, ranges, undo/redo, drag-and-drop,
  duplicates, blank pages with custom dimensions, four-side crop margins and
  persistent server-side drafts.
- Stable version groups, revision names/notes, restore-as-new-version and
  duplicate; configurable per-group retention.
- Version lineage for source and derived documents, with owner-scoped listing
  and quick comparison between the current document and another version.
- Trash with restore, permanent deletion, retention cleanup and empty-trash.
- Durable worker queue with attempt-scoped leases, heartbeats, cancellation,
  retries, source-job output cleanup, progress and ZIP bundles.
- Public SEO pages for 32 tools with static metadata, canonical URLs, Open Graph,
  JSON-LD, a generated sitemap and noindex protection for private routes.
- Administration, audit log, security events, limits and feature flags.
- EN/RO UI, light/dark/system themes, responsive layout.
- Python/backend/frontend tests, isolated PostgreSQL + Playwright E2E CI,
  production deployment and scoped daily backups.

## High-value next steps

1. **Cryptographic signing and trust** — an isolated, user-controlled signing
   path (for example pyHanko with a user-provided PKCS#12 key or hardware-backed
   provider), certificate chain building, CRL/OCSP, EU trusted lists and clear
   separation between integrity, trust and qualification. Never persist private
   keys or label visual signatures as qualified.
2. **PDF/A** — Ghostscript conversion is feasible, but independent conformance
   validation (veraPDF or equivalent) is not installed on this host. Do not
   advertise PDF/A compliance until conversion and independent validation are
   both verified.
3. **PDF to editable office / table export** — evaluate locally licensed
   reconstruction libraries; text extraction is not layout-preserving DOCX and
   must not be advertised as such.
4. **Native annotation editing** — inspection and deletion of non-widget
   annotations are implemented; creating/moving native annotations and editing
   their properties remain deferred.
5. **Immutable version snapshots** — history is a lineage with restorable copies,
   not a cryptographically immutable archive. Tamper-proof claims require a
   separate design.
6. **Shared rate limiting** — PostgreSQL-backed limiter if the API is scaled
   beyond one process.
7. **Resend email** — configure a DocForge-specific key, verify sender domain,
   enable email verification/reset without manual link sharing.
8. **Advanced comparison** — page-level textual summary and visual overlay with
   bounded rendering are implemented; exportable comparison reports and
   pixel-region diff reports remain deferred.
9. **ClamAV integration** — optional bounded malware scanning of uploads if the
   instance serves untrusted public users.
10. **Accessibility audit** — automated axe checks plus manual screen-reader and
    keyboard testing for the editor, viewer and workflow designer.
11. **Observability** — richer queue/storage metrics and alerting without a full
    monitoring stack; backup status is already visible in administration.
12. **Backup observability** — failure notifications and periodic isolated restore
    drills; the daily scoped backup timer and status file are installed.
13. **Production-like NGINX E2E** — the isolated CI suite still uses Vite Preview;
    a controlled NGINX-based path would close the remaining gap.

## Explicit non-goals / limitations

- No AI summarization, generation or external document processing.
- No advertising or third-party analytics.
- No password cracking or permission bypass.
- No claim of forensic secure deletion.
- No universal PDF text editing: embedded fonts, glyph encodings and scanned
  pages make that unreliable. DocForge uses explicit overlays and documents the
  limitation.
- No support for executing document JavaScript or embedded active content.
- SEO pages describe real implemented behavior; features disabled on a server are
  marked as disabled instead of being advertised as available.
