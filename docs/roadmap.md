# Roadmap and known gaps

## Implemented in 1.0

- Private account system, invitations, TOTP, sessions, API tokens.
- Document library, temporary processing, quotas, folders, tags, favorites.
- PDF.js viewer with text layer, search, outline, links, password support.
- Overlay editor with text, images, shapes, ink, highlights and visual signatures.
- Page operations, compression (including target size), OCR, conversion,
  metadata, encryption, redaction, signature inspection, forms, comparison.
- Durable worker queue with cancellation, retries, progress and ZIP bundles.
- Administration, audit log, security events, limits and feature flags.
- EN/RO UI, light/dark/system themes, responsive layout.
- Automated unit and end-to-end tests; production deployment.

## High-value next steps

1. **Cryptographic signing** — add a standards-aware signing path (for example an
   isolated pyHanko worker) for user-provided PKCS#12 keys or a hardware-backed
   provider. Never persist private keys; never label visual signatures as
   qualified.
2. **Signature trust** — certificate chain building, CRL/OCSP, EU trusted lists
   and clear separation between integrity, trust and qualification.
3. **PDF/A** — validated conversion with ICC profiles and conformance checks.
4. **Booklet/N-up and imposition** — bounded page-layout tooling.
5. **PDF to editable office** — only with explicit fidelity warnings; do not claim
   Word equivalence.
6. **Form flattening** — appearance generation and flattening after filling.
7. **Annotation editing** — move/delete existing PDF annotations where safe.
8. **Durable worker leases** — shorter heartbeat intervals and explicit lease
   tokens to reduce recovery windows.
9. **Shared rate limiting** — Redis or PostgreSQL-backed limiter if the API is
   scaled beyond one process.
10. **Resend email** — configure a DocForge-specific key, verify sender domain,
    enable email verification/reset without manual link sharing.
11. **ClamAV integration** — optional bounded malware scanning of uploads if the
    instance serves untrusted public users.
12. **Accessibility audit** — automated axe checks plus manual screen-reader and
    keyboard testing for the editor and viewer.
13. **Observability** — add queue/storage metrics and alerting without deploying a
    full monitoring stack.
14. **Backup automation** — project-scoped timer with disk-usage alerts and
    periodic isolated restore drills.

## Explicit non-goals / limitations

- No AI summarization, generation or external document processing.
- No advertising or third-party analytics.
- No password cracking or permission bypass.
- No claim of forensic secure deletion.
- No universal PDF text editing: embedded fonts, glyph encodings and scanned
  pages make that unreliable. DocForge uses explicit overlays and documents the
  limitation.
- No support for executing document JavaScript or embedded active content.
