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
| Backup restore drill | Pending | Must use isolated database and storage |
| Isolated integration tests | Pending | PostgreSQL/workflow/batch coverage |
| Confirmed defect review | Partial | Continue through milestones |

## Milestone B — document automation

| Area | Status | Notes |
| --- | --- | --- |
| Workflow definitions/CRUD | Pending | Migration 003, owner-scoped |
| Workflow validation | Pending | Explicit allowlist, step compatibility |
| Workflow execution | Pending | One durable job, ordered steps, snapshot params |
| Workflow UI | Pending | `/app/workflows`, templates |
| Batch individual processing | Pending | Bounded, partial success, ZIP |
| Batch UI | Pending | Integrate with library/tools |
| Workflow/batch tests | Pending | Cancellation, failure, ownership |

## Milestone C — professional workspace

| Area | Status | Notes |
| --- | --- | --- |
| Multi-source organizer | Pending | Multiple authorized PDFs in one plan |
| Selection/ranges/keyboard/touch | Pending | Extend `/app/organize/{id}` |
| Separate four-side crop margins | Pending | Extend page plan/helper |
| Organizer drafts | Pending | Persistent server-side plan |
| Version names/notes/revision | Pending | Migration and APIs |
| Restore old version as new | Pending | Never overwrite history |
| Version retention/deletion | Pending | Owner-scoped |
| Library bulk actions/filters | Pending | Selection, bulk move/tag/trash |
| Editor enhancements | Pending | Selection/alignment/stamps where practical |

## Milestone D — advanced document functionality

| Area | Status | Notes |
| --- | --- | --- |
| Form inspection/validation | Pending | Field types, constraints, Unicode |
| Form appearances | Pending | Visible values across readers |
| Form flattening | Pending | Dedicated validated operation |
| PDF/A conversion | Pending | Ghostscript profile support |
| PDF/A independent validation | Blocked/Pending | Evaluate veraPDF availability |
| Visual comparison | Pending | Overlay, changed-page summary, bounded memory |
| Native annotation management | Pending | Inspect/edit supported subtypes |
| OCR languages/exports | Pending | Installed packs, hOCR/TSV/DOCX |
| PDF→DOCX / table export | Deferred/Pending | Evaluate local libraries and licenses |

## Milestone E — product polish

| Area | Status | Notes |
| --- | --- | --- |
| Bilingual SEO | Pending | `/ro/tools/...`, hreflang, localized sitemap |
| Static public rendering | Partial | Metadata + noscript; evaluate route splitting |
| Accessibility | Pending | axe checks, keyboard/touch review |
| Mobile comparison/organizer | Pending | Responsive verification |
| Operational visibility | Partial | Backup status added |
| Dependency/CI policy | Pending | Enforcing audit/secrets/SBOM |
| Production-like NGINX E2E | Pending | Isolated config |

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
