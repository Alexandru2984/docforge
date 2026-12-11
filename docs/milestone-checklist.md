# DocForge milestone checklist

Continuation notes for the 1.4/1.5 development cycle. Update this file after each
verified milestone so another session can resume from the repository alone.

Baseline: `d14ce5fc22d5cc93540a52c61775515aa88b1b68` (1.3.0), production
`https://docforge.micutu.com`.

## Status legend

- **Verified** — implemented, tested and deployed/checked.
- **Implemented** — code exists, tests may be partial.
- **Partial** — some requested behavior exists.
- **Deferred** — intentionally not implemented in this cycle.
- **Blocked** — requires a credential, external validator or authorization.

## Milestone A — reliability foundation

| Area | Status | Notes |
| --- | --- | --- |
| Repository baseline | Verified | Clean tree, 1.3.0, CI green |
| Backup staging/atomic publish | Verified | `.partial-*`, checksums, archive validation, publish after success |
| Backup consistency guard | Verified | Storage first, document summary before/after dump, bounded retries |
| Backup disk-space check | Verified | Rejects when 2× data + 256 MiB is unavailable |
| Backup status visibility | Implemented | `/admin/stats` reads `/var/lib/docforge/backup-status.json` |
| Encrypted offsite backup via rclone | Verified | `gdrive-vps-crypt:docforge`, remote retention 7 days |
| Backup restore drill | Verified | Isolated DB restore + storage extraction, migrations 003–005 applied |
| Isolated integration tests | Verified | CI PostgreSQL applies all migrations and Playwright runs workflows/batch |
| Confirmed defect review | Partial | Continue through milestones |

## Milestone B — document automation

| Area | Status | Notes |
| --- | --- | --- |
| Workflow definitions/CRUD | Verified | Migration 003, owner-scoped, templates |
| Workflow validation | Verified | Explicit allowlist, each/combined simulation, 30-operation bound |
| Workflow execution | Verified | One durable job, ordered steps, snapshot params, step results |
| Workflow UI | Verified | `/app/workflows`, `/app/workflows/:id`, run panel/history |
| Batch individual processing | Verified | Bounded 10, partial success, per-item errors |
| Batch UI | Verified | `/app/batch`, signatures, folder output |
| Workflow/batch tests | Verified | API, UI and helper tests; cancellation via existing job lease |

## Milestone C — professional workspace

| Area | Status | Notes |
| --- | --- | --- |
| Multi-source organizer | Verified | Up to 20 owner-authorized PDFs |
| Selection/ranges/keyboard/touch | Verified | Select all/clear/shift-range, keyboard, touch buttons, undo/redo |
| Separate four-side crop margins | Verified | Per-page margins in API/helper/UI |
| Organizer drafts | Verified | Migration 005, owner-scoped server drafts |
| Version names/notes/revision | Verified | Migration 004, viewer editing and operation attribution |
| Restore old version as new | Verified | New version, history preserved |
| Version retention/deletion | Verified | Configurable count; old versions move to trash |
| Library bulk actions/filters | Partial | Bulk trash/select exists; bulk move/tag/download and advanced saved filters pending |
| Editor enhancements | Partial | Existing overlay editor preserved; advanced grouping/stamps pending |

## Milestone D — advanced document functionality

| Area | Status | Notes |
| --- | --- | --- |
| Form inspection/validation | Verified | Hierarchical fields, types, required/read-only/options/max length, Unicode |
| Form appearances | Verified | Embedded DejaVu font appearance streams |
| Form flattening | Verified | Widgets flattened, other annotations preserved |
| PDF/A conversion | Deferred | Ghostscript conversion feasible but not activated |
| PDF/A independent validation | Blocked | veraPDF absent; no compliance claim |
| Visual comparison | Verified | Page summary, changed-page navigation, overlay, bounded canvas release |
| Native annotation management | Partial | Inspect/delete non-widget; create/move/properties deferred |
| OCR languages/exports | Partial | ron/eng installed; selected pages + text sidecar implemented; hOCR/TSV deferred |
| PDF→DOCX / table export | Deferred | No justified local library installed |

## Milestone E — product polish

| Area | Status | Notes |
| --- | --- | --- |
| Bilingual SEO | Pending | English tool pages done; Romanian routes/hreflang pending |
| Static public rendering | Partial | Metadata + noscript; bundle splitting not evaluated |
| Accessibility | Partial | Keyboard/touch organizer and semantic controls; axe review pending |
| Mobile comparison/organizer | Partial | Responsive layouts checked at smoke level |
| Operational visibility | Partial | Backup/admin status added; richer metrics pending |
| Dependency/CI policy | Partial | Enforcing runtime audit, Python syntax, SBOM artifact |
| Production-like NGINX E2E | Pending | CI still uses Vite Preview |

## Current blocking/external items

- Resend requires an authorized DocForge-specific API key.
- PDF/A conformance requires an independent validator (veraPDF or equivalent);
  conversion success alone is not a compliance claim.
- Cryptographic signing/trust infrastructure is not authorized/available; keep
  disabled and document only.
- rclone uses the existing encrypted VPS remote (`gdrive-vps-crypt`) under the
  DocForge-scoped `docforge/` prefix. No other folder is modified.

## Operational notes

- Backup service now reads `/etc/docforge/backup.env` (optional) and writes
  `/var/lib/docforge/backup-status.json` (root:docforge 0640).
- Offsite backup uses `RCLONE_CONFIG=/home/micu/.config/rclone/rclone.conf`
  because the configuration is owned by the interactive account; no credentials
  are copied into the repository.
- Local and offsite retention are independent (`RETENTION_DAYS` and
  `BACKUP_RCLONE_RETENTION_DAYS`).
