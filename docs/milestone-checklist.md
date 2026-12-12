# DocForge milestone checklist

Continuation notes for the 1.4/1.5 development cycle. Update this file after each
verified milestone so another session can resume from the repository alone.

Baseline: `d14ce5fc22d5cc93540a52c61775515aa88b1b68` (1.3.0), production
`https://docforge.micutu.com`.

## Current stabilization review

### Final 2.0 gates

The starting point is deployed 1.7.1 (`f834494be414d6512ceb6d748167689efcac4526`)
and repository revision `01463ba09472ad65775d9f2624b55b8bc4875348`.

| Gate | Existing evidence | Remaining work | Release impact |
| --- | --- | --- | --- |
| Publication and recovery | Atomic document publication, attempt-scoped recovery, quota and pre-commit interruption tests | Drop the final acknowledgment deterministically, exercise rollback and unavailable reconciliation, and check retries and source deletion | Required |
| Authorization | Synthetic owner, member, administrator and token boundary checks | Extend to remaining private and administrative mutations | Required |
| Document output | Representative conversions, page geometry, forms and independent PDF/A validation | Exercise editor export and representative complex documents, and fix incorrect output within supported formats | Required for supported behavior |
| Instrumentation and supply chain | ASan/UBSan lifecycle, leak-checked unit tests, frontend and runtime inventories | Evaluate worker instrumentation and add practical transitive validator inventory | Record evidence and tooling limits |
| Backup and recovery | Synthetic concurrent restore with file hash checks | Restore a snapshot taken across an active publication and reconcile its manifest | Required |
| Browser and production | Hosted cross-browser smoke and Lighthouse, public production smoke | Verify exact commit, preserve rollback and run authenticated smoke if an administrator issues an invitation | Public verification required. Record any account-access blocker. |

The deferred features and documented limits in the
[release-readiness report](release-readiness.md) do not extend these gates.

The [release-readiness report](release-readiness.md) tracks the 1.7.1 gates.
Hosted and production verification have separate entries there.

- [x] Confirm the published 1.7.0 source and the baseline CI run.
- [x] Test atomic output publication, lease recovery and quota contention in
  isolated PostgreSQL.
- [x] Verify private resource ownership and token-scope regressions.
- [x] Check mixed-page overlay geometry and PDF/A failure reporting.
- [x] Restore an isolated backup after a concurrent document change.
- [x] Record hosted CI and browser results for the exact release source.
- [x] Verify public activation and retained rollback artifacts.
- [ ] Complete authenticated production smoke with a dedicated test account.

The [independent review](independent-review.md) is the evidence checklist for
1.7. The tables below record historical milestone states. Current PDF/A-1b,
PDF/A-2b and PDF/A-3b conversion and veraPDF validation are implemented. The
stabilization cycle adds Romanian landing/help/privacy, editing for square and
text-note annotations, and Lighthouse and C++ quality checks.

## Historical status legend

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


## 1.5 status

| Area | Status | Notes |
| --- | --- | --- |
| PDF→DOCX text-first | Verified | LibreOffice HTML→DOCX, page breaks, Unicode, DOCX package validation |
| PDF→DOCX layout/OCR | Implemented | Best-effort layout and OCR-assisted modes; fidelity warning |
| PDF table CSV/XLSX | Verified | Aligned-text detection, selected pages, multi-sheet XLSX, formula-safe cells |
| PDF/A conversion | Verified | Ghostscript PDF/A-2b; 1b/3b exposed |
| PDF/A independent validation | Verified | veraPDF 1.30.4; conversion/validation separate; report download |
| PDF repair / linearization | Verified | qpdf output validation |
| Native annotation creation | Verified | highlight/underline/strikeout/note/free-text/ink/square/line/stamp |
| Native annotation move/edit | Deferred | creation/deletion and inspection only |
| Bookmark editor | Verified | nested tree, validated destinations, output validation |
| Comparison report | Verified | JSON report output; page summaries/overlay |
| Visual difference regions | Deferred | overlay exists; pixel-region report not implemented |
| Command palette | Verified | Ctrl/Cmd+K tools/sections/authorized documents |
| Library bulk operations | Verified | move/tag/ZIP plus existing trash/select |
| OCR selected pages/sidecar | Verified | additional languages require installed packs |
| Bilingual SEO | Deferred | English 37 tool pages complete; Romanian routes pending |
| Accessibility/Lighthouse CI | Deferred | semantic/keyboard/touch work only; no axe/Lighthouse gate |
| Production-like NGINX E2E | Deferred | CI uses Vite Preview |
| C++ sanitizers/static analysis | Deferred | existing unit/build checks only |
| Cryptographic signing/trust | Deferred/Blocked | no key lifecycle/trust infrastructure |
| Resend | Blocked | no DocForge-specific credential |

## 1.6 status

| Area | Status | Notes |
| --- | --- | --- |
| Editor multi-selection | Verified | Ctrl/Shift selection and selection rectangle |
| Grouping / ungrouping | Verified | Flat group ids, group move/resize, draft persistence |
| Alignment / distribution | Verified | Left/right/top/bottom/center and horizontal/vertical distribution |
| Layer ordering | Verified | Front/back/forward/backward |
| Lock / visibility / rotation | Verified | Persisted in drafts; hidden objects omitted from export |
| Text formatting and stamps | Verified | Bold/italic/underline/line height/background/border and fixed stamps |
| Copy/paste/cross-page | Verified | Clipboard and duplicate selected objects |
| Native annotation visual placement | Verified | Page preview drag sets annotation rectangle; numeric precision remains |
| Native annotation direct move/resize | Deferred | Existing annotations still use numeric/property workflow |
| Visual comparison regions/tolerance | Verified | Bounded 72 DPI raster diff, regions and tolerance |
| Comparison reports | Verified | JSON and HTML outputs plus text report |
| Preflight inspection | Verified | Page boxes, fonts, images, color spaces, layers, declared standards |
| Romanian public tool pages | Verified | 37 pages, `/ro/tools`, hreflang, localized sitemap |
| Romanian root/help/privacy | Deferred | Tool pages localized; remaining public pages stay English |
| Static fallback rendering | Verified | Visible static HTML removed by external script on SPA start |
| Route-level code splitting | Verified | Authenticated pages lazy-loaded; public initial bundle excludes PDF.js |
| Bundle budgets | Verified | Initial JS 163.5 KiB gzip, CSS 11.1 KiB gzip enforced |
| Axe accessibility smoke | Verified | Public and core authenticated pages, serious/critical rules |
| Lighthouse LCP/CLS/TBT | Deferred | Bundle budgets measured; no Lighthouse score claimed |
| Production-like NGINX CI | Verified | Isolated NGINX, static routes, headers, MIME, API proxy |
| C++ sanitizers/static analysis | Deferred | Existing build/unit checks only |
| Signing/trust, Resend, ClamAV | Blocked/Deferred | No authorized credential or trust infrastructure |
