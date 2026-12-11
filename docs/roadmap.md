# Roadmap and known gaps

## Implemented through 1.3

- Private account system, invitations, TOTP, sessions, API tokens.
- Document library, temporary processing, quotas, folders, tags, favorites.
- PDF.js viewer with text layer, search, outline, links, password support.
- Overlay editor with text, images, shapes, ink, highlights, visual signatures,
  object duplication/nudging and persistent server-side drafts.
- Page operations, compression (including target size), OCR, conversion,
  metadata/font inspection, encryption, redaction, signature inspection, forms,
  comparison, N-up/booklet imposition, cropping and attachment extraction.
- Dedicated page organizer (`/app/organize/{id}`) that applies an ordered,
  declarative plan in one job: reorder, duplicate, delete, insert blank pages,
  per-page rotation and uniform per-page crop margins.
- Version lineage for source and derived documents, with owner-scoped listing
  and quick comparison between the current document and another version.
- Trash with restore, permanent deletion, retention cleanup and empty-trash.
- Durable worker queue with attempt-scoped leases, heartbeats, cancellation,
  retries, source-job output cleanup, progress and ZIP bundles.
- Public SEO pages for 31 tools with static metadata, canonical URLs, Open Graph,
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
2. **PDF/A** — validated conversion with ICC profiles and an independent
   conformance validator (for example veraPDF) before claiming compliance.
3. **Reusable workflows** — bounded sequential OCR → cleanup → rotate → merge →
   compress templates using the existing job queue.
4. **PDF to editable office** — only with explicit fidelity warnings; do not claim
   Word equivalence.
5. **Form flattening** — appearance generation and flattening after filling.
6. **Annotation editing** — move/delete existing PDF annotations where safe.
7. **Immutable version snapshots** — current history is a lineage of derived
   documents. True snapshots, restore-as-new-version and retention policies are
   not implemented.
8. **Shared rate limiting** — PostgreSQL-backed limiter if the API is scaled
   beyond one process.
9. **Resend email** — configure a DocForge-specific key, verify sender domain,
   enable email verification/reset without manual link sharing.
10. **Advanced comparison** — visual region diff, navigation and exportable
    reports; textual totals/truncation and side-by-side viewing already work.
11. **ClamAV integration** — optional bounded malware scanning of uploads if the
    instance serves untrusted public users.
12. **Accessibility audit** — automated axe checks plus manual screen-reader and
    keyboard testing for the editor and viewer.
13. **Observability** — queue/storage metrics and alerting without a full
    monitoring stack.
14. **Backup observability** — failure notifications and periodic isolated restore
    drills; the daily scoped backup timer is installed.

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
