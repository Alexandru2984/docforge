# Roadmap and known gaps

## Implemented through 1.5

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
- Public SEO pages for 37 tools with static metadata, canonical URLs, Open Graph,
  JSON-LD, a generated sitemap and noindex protection for private routes.
- Administration, audit log, security events, limits and feature flags.
- EN/RO UI, light/dark/system themes, responsive layout.
- Python/backend/frontend tests, isolated PostgreSQL + Playwright E2E CI,
  production deployment and scoped daily backups.

## High-value next steps

1. **Cryptographic signing and trust** — isolated user-controlled signing with
   PKCS#12/hardware-backed keys, certificate chain building, CRL/OCSP, EU trusted
   lists and clear separation between integrity, trust and qualification. Never
   persist private keys or label visual signatures as qualified.
2. **Editor multi-selection and grouping** — multi-object selection, alignment,
   distribution, grouping, locking, reusable stamps and cross-page object copy.
   Existing overlay editing, drafts and autosave remain stable.
3. **Bilingual public SEO** — natural Romanian route/content strategy with
   reciprocal hreflang, localized metadata and sitemap entries. Do not duplicate
   English pages mechanically.
4. **Accessibility and performance gates** — axe-core checks, keyboard/screen-reader
   review, Lighthouse lab budgets and public route/code splitting.
5. **Production-like NGINX CI** — isolated vhost test for static routes, CSP,
   cache headers, direct navigation and downloads, replacing sole reliance on
   Vite Preview.
6. **Advanced comparison reports** — visual difference regions and exportable
   HTML/PDF reports; text/page summaries and overlay already work.
7. **Immutable version snapshots** — current history is a lineage with restorable
   copies, not a tamper-proof archive.
8. **Shared rate limiting** — PostgreSQL-backed limiter if the API is scaled
   beyond one process.
9. **Resend email** — configure a DocForge-specific key and verified sender domain.
10. **ClamAV integration** — optional bounded malware scanning for untrusted
    uploads.
11. **Observability** — richer queue/storage metrics and backup failure
    notifications without a separate monitoring stack.
12. **PDF/X and advanced preflight** — only with independent validation evidence.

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
