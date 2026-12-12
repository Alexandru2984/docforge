# Roadmap and known gaps

The [release-readiness report](release-readiness.md) records the evidence for
DocForge 2.0.0 and the scope of publication, authorization, conversion,
recovery and production verification.

## Implemented through 1.6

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
- Local PDF→DOCX reconstruction (text-first/best-effort/OCR), PDF table extraction
  to CSV/XLSX, qpdf repair/linearization, PDF/A conversion with independent veraPDF
  validation and report, native annotation creation, bookmark/outline editing and
  a Ctrl/Cmd+K command palette.
- Professional editor multi-selection, grouping, alignment/distribution, layer
  ordering, locking, visibility, rotation, text formatting, stamps, copy/paste,
  cross-page duplication and persistent draft compatibility.
- Bilingual English/Romanian public tool pages with reciprocal hreflang,
  localized sitemap, static fallback content and lazy-loaded authenticated code.
- Visual comparison regions/tolerance, HTML/JSON reports, technical inspection
  and production-like NGINX CI.
- Public SEO pages for 37 tools (74 localized pages) with static metadata, canonical URLs, Open Graph,
  JSON-LD, a generated sitemap and noindex protection for private routes.
- Administration, audit log, security events, limits and feature flags.
- EN/RO UI, light/dark/system themes, responsive layout.
- Python/backend/frontend tests, isolated PostgreSQL + Playwright E2E CI,
  production deployment and scoped daily backups.

## Stabilization

The current cycle adds direct editing for square and text-note annotations,
Romanian landing/help/privacy pages, Lighthouse checks and a synthetic restore
drill. See the [independent review](independent-review.md) for coverage.

## High-value next steps

1. **Cryptographic signing and trust** — isolated user-controlled signing with
   PKCS#12/hardware-backed keys, certificate chain building, CRL/OCSP, EU trusted
   lists and explicit separation between integrity, trust and qualification.
   Server-side signing remains disabled pending a separate security design.
2. **Additional native annotation subtypes** — validate appearance preservation
   and geometry before enabling edits for more types.
3. **Performance characterization** — measure browser and worker resource use
   with representative documents and collect field data where appropriate.
4. **Document output matrix** — expand representative fixtures and independent
   inspection for conversion, form and PDF manipulation edge cases.
5. **Editor nested groups and advanced layout** — flat group ids are implemented;
   nested groups, smart guides and richer object templates remain.
6. **Immutable version snapshots** — current history is a lineage with restorable
   copies, not a tamper-proof archive.
7. **Shared rate limiting** — PostgreSQL-backed limiter if the API is scaled
   beyond one process.
8. **Resend email** — configure a DocForge-specific key and verified sender domain.
9. **ClamAV integration** — optional bounded malware scanning for untrusted
   uploads.
10. **Observability** — richer queue/storage metrics and backup failure
    notifications without a separate monitoring stack.
11. **PDF/X and advanced preflight** — only with independent validation evidence.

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
