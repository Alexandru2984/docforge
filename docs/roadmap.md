# Roadmap and known gaps

## Implemented through 1.2

- Private account system, invitations, TOTP, sessions, API tokens.
- Document library, temporary processing, quotas, folders, tags, favorites.
- PDF.js viewer with text layer, search, outline, links, password support.
- Overlay editor with text, images, shapes, ink, highlights, visual signatures,
  object duplication/nudging and persistent server-side drafts.
- Page operations, compression (including target size), OCR, conversion,
  metadata/font inspection, encryption, redaction, signature inspection, forms,
  comparison, N-up/booklet imposition, cropping and attachment extraction.
- Trash with restore, permanent deletion, retention cleanup and empty-trash.
- Durable worker queue with attempt-scoped leases, heartbeats, cancellation,
  retries, source-job output cleanup, progress and ZIP bundles.
- Administration, audit log, security events, limits and feature flags.
- EN/RO UI, light/dark/system themes, responsive layout.
- Python/backend/frontend tests, isolated PostgreSQL + Playwright E2E CI,
  production deployment and scoped daily backups.

## High-value next steps

1. **Cryptographic signing** — add a standards-aware signing path (for example an
   isolated pyHanko worker) for user-provided PKCS#12 keys or a hardware-backed
   provider. Never persist private keys; never label visual signatures as
   qualified.
2. **Signature trust** — certificate chain building, CRL/OCSP, EU trusted lists
   and clear separation between integrity, trust and qualification.
3. **PDF/A** — validated conversion with ICC profiles and conformance checks.
4. **Dedicated page organizer** — the current tools support visual page
   selection/reordering and single-operation page jobs; a unified
   drag-and-drop organizer that batches rotate/delete/duplicate/insert/reverse/
   crop into one declarative job remains the next workspace milestone.
5. **Document versions** — source/derived version grouping, restore/duplicate and
   version comparison. Trash is implemented; version history is not.
6. **Reusable workflows** — bounded sequential OCR → cleanup → rotate → merge →
   compress templates using the existing job queue.
7. **PDF/A** — validated conversion with ICC profiles and conformance checks.
8. **PDF to editable office** — only with explicit fidelity warnings; do not claim
   Word equivalence.
9. **Form flattening** — appearance generation and flattening after filling.
10. **Annotation editing** — move/delete existing PDF annotations where safe.
11. **Advanced signature inspection** — chain/trust/OCSP/CRL and EU trusted lists,
    with explicit separation from qualified-signature claims.
12. **Cryptographic signing** — isolated, user-controlled signing workflow after a
    verified key-lifecycle design.
13. **Shared rate limiting** — PostgreSQL-backed limiter if the API is scaled
    beyond one process.
14. **Resend email** — configure a DocForge-specific key, verify sender domain,
    enable email verification/reset without manual link sharing.
15. **Advanced comparison** — visual region diff, navigation and exportable
    reports; textual totals/truncation and side-by-side viewing already work.
16. **ClamAV integration** — optional bounded malware scanning of uploads if the
    instance serves untrusted public users.
17. **Accessibility audit** — automated axe checks plus manual screen-reader and
    keyboard testing for the editor and viewer.
18. **Observability** — queue/storage metrics and alerting without a full
    monitoring stack.
19. **Backup observability** — failure notifications and periodic isolated restore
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
