# API notes

The machine-readable specification is [openapi.yaml](openapi.yaml), also served at
`https://docforge.micutu.com/api/v1/openapi.yaml`.

Base URL: `https://docforge.micutu.com/api/v1`

## Authentication

### Browser session

- `POST /auth/login` sets an HttpOnly `__Host-df_session` cookie (Secure,
  SameSite=Lax).
- The login/`/auth/me` response includes `csrf_token`.
- Every mutating request authenticated by cookie must send
  `X-CSRF-Token: <csrf_token>`.
- Sessions are revoked server-side on logout, password change/reset and account
  disable.

### API token

- Create one in Settings → API tokens.
- Send `Authorization: Bearer df_...`.
- Tokens work for documents/jobs only; profile, account, session, security and
  administration endpoints reject bearer credentials.
- Tokens are hashed at rest and shown once.
- `POST /auth/api-tokens` accepts an optional nonempty `scopes` array drawn
  from `documents:read`, `documents:write`, `jobs:read` and `jobs:write`.
  Omitting it retains all four scopes.

## Errors

```json
{
  "error": {
    "code": "signature_confirmation_required",
    "message": "This document contains digital signatures...",
    "details": { "signed_documents": [{ "id": "...", "name": "contract.pdf" }] }
  }
}
```

Common codes: `authentication_required`, `session_expired`, `csrf_failed`,
`forbidden`, `not_found`, `rate_limited`, `quota_exceeded`,
`unsupported_type`, `document_not_ready`, `encrypted`, `password_required`,
`signature_confirmation_required`, `too_many_jobs`,
`document_not_ready`, `job_not_ready`.

## Upload

```bash
curl -b cookies.txt -H "X-CSRF-Token: $CSRF" \
  -F "file=@contract.pdf" -F "file=@scan.png" \
  https://docforge.micutu.com/api/v1/documents
```

Add `-F temporary=true` and/or `-F folder_id=<uuid>`. The response contains
documents in `processing`; poll `GET /documents/{id}` until `ready` or `error`.
An `analyze` job is created automatically.

## Jobs

```bash
curl -b cookies.txt -H "X-CSRF-Token: $CSRF" \
  -H "Content-Type: application/json" \
  -d '{
    "kind": "compress",
    "document_ids": ["<uuid>"],
    "params": { "preset": "balanced", "target_bytes": 5242880 }
  }' \
  https://docforge.micutu.com/api/v1/jobs
```

Then poll `GET /jobs/{id}`. Outputs are document UUIDs in `output_ids`;
download one or all through `GET /jobs/{id}/download`. Cancellation is
`POST /jobs/{id}/cancel`.

A completed job exposes its full committed output list. Batch reports can
describe failures alongside successfully published outputs. Trashed or purged
outputs are unavailable from the job output list and download routes.

`repair_pdf` accepts a PDF whose analysis failed. Supply
`confirm_signatures: true` to acknowledge that repair may invalidate digital
signatures that analysis could not inspect. The source remains available
separately.

Document passwords for `encrypt`/`decrypt` go in the top-level `password` field
and are encrypted in `job_secrets` until the worker claims the job. They are not
written to job params or logs.

## Tool kinds and parameters

| Kind | Key params |
| --- | --- |
| `merge` | `name` |
| `split` | `mode` (`each_page`/`chunks`/`ranges`), `chunk_size`, `ranges[]` |
| `nup` / `booklet` | `cols`, `rows`, `page_size`, `landscape`, `margin_mm`, `gap_mm` |
| `crop_pages` | `margin_mm`, `pages` |
| `organize` | `pages[]`: ordered `{source, rotate?, crop_mm?}` or `{blank: true}` |
| `extract_pages` / `remove_pages` | `pages` (`1-3,7,z`) |
| `reorder_pages` | `order` (array of page numbers) |
| `rotate_pages` | `rotations[] {pages, angle}` or `pages`, `angle` |
| `reverse_pages`, `odd_even`, `extract_images`, `remove_blank`, `pdf_to_text` | none |
| `insert_blank` | `after_page`, `count` |
| `compress` | `preset`, `dpi`, `quality`, `target_bytes`, `target_total_bytes` |
| `images_to_pdf` | `page_size`, `margin_mm`, `name` |
| `pdf_to_images` | `pages`, `format` (`png`/`jpeg`), `dpi` |
| `office_to_pdf` | none |
| `ocr` | `language`, `mode` (`skip`/`redo`/`force`), `deskew`, `rotate_pages` |
| `watermark` | `text`, `opacity`, `rotation`, `fontSize`, `color` |
| `page_numbers` | `text`, `position`, `fontSize`, `start`, `color` |
| `metadata_edit` | `metadata.title/author/subject/keywords/creator/producer` |
| `metadata_strip`, `sanitize` | Stripping preserves attachments and other structures. Sanitization accepts `remove_forms` and `remove_annotations`. |
| `encrypt` | top-level `password`, `allow_print`, `allow_copy` |
| `decrypt` | top-level `password` |
| `redact` | `pages[] {page, rects[{x,y,w,h}]}`, `terms[]`, `sanitize` |
| `extract_attachments` | none |
| `compare` | none; result contains text diff and metadata |
| `editor_export` | `overlay.pages`, `name` |
| `fill_forms` | `values` object, keyed by the full hierarchical field name. Multi-select choice fields accept an array of export values. |
| `flatten_forms` | none; renders appearances and removes form widgets |
| `pdf_to_docx` | `mode` (`text`/`layout`/`ocr`), `pages` |
| `extract_tables` | `pages`, `format` (`csv`/`xlsx`), `min_rows`, `min_columns` |
| `repair_pdf`, `linearize_pdf` | none |
| `pdfa` | `profile` (`2b`/`1b`/`3b`); result separates conversion and independent validation |
| `add_annotations` | `items[] {page,type,rect,color,opacity,contents,border_width}` |
| `set_outline` | `outline[] {title,page,children[]}` |
| `delete_annotations` | `items[] {page, index}` for non-widget native annotations |
| `workflow` | internal job kind created by `/workflows/{id}/run` |
| `batch` | internal job kind created by `/batch` |

Coordinates for overlays and redactions are normalized 0–1 from the top-left of
the visible page. Editor exports flatten page rotation first.

The `organize` plan is ordered and declarative. Repeating a source page
duplicates it, omitting a page deletes it, and a blank entry inserts a page.
Rotation accepts multiples of 90 degrees; crop is a uniform margin in
millimetres per page. The worker rebuilds the PDF from the plan in one job.

## Workflows and batch processing

- `GET /workflows` and `POST /workflows` manage saved, owner-scoped workflows.
- `PATCH`/`DELETE /workflows/{id}` update or remove a definition.
- `POST /workflows/{id}/duplicate` copies a definition.
- `POST /workflows/validate` validates an ordered plan against selected
  documents without executing it.
- `POST /workflows/{id}/run` snapshots the definition and selected documents into
  one durable `workflow` job. The job result records every step, its mode and
  output names. A failed step names the step index and kind.
- `GET /workflows/{id}/runs` returns execution history.
- `GET /workflows/capabilities` lists operations allowed in workflows and batch
  mode (including whether `each` or `combined` is supported).
- `POST /batch` applies one `each`-capable operation independently to up to ten
  documents. Successful items are registered even when another item fails; the
  result contains `items`, `succeeded`, `failed` and `partial`.
- Both execution endpoints accept an optional owner-scoped `folder_id`.
  Outputs are registered in that folder. If it is removed before
  registration, the job reports `output_folder_unavailable`.

Workflow step parameters are validated against an explicit allowlist. Arbitrary
commands, passwords, executable paths and unsupported job kinds are rejected.
The plan is simulated before execution; a step with `each` applies to every
current document and a `combined` step consumes the current set and produces one
document. Workflow intermediates stay inside the job directory and are cleaned
up with it.

## Versions

`GET /documents/{id}/versions` returns the owner-scoped lineage for a document:
the root source, the current document and any documents derived from the root
through jobs or other supported operations. Each entry includes the normal
document fields plus `is_current` and `is_root`. The endpoint never returns
another user's documents. Version history is lineage-based; it is not an immutable
snapshot/archive system. `POST /documents/{id}/versions/{version_id}/restore`
creates a new version in the same group without overwriting later history, and
`.../duplicate` creates an independent document. Version names and revision notes
are editable through `PATCH /documents/{id}` with `version_name`/`version_note`.

## Selected downloads

`POST /documents/bulk-download` accepts `{"ids": [...]}` for up to 100 owner
documents and returns the original file for a single id or a ZIP archive for
multiple ids. Names are de-duplicated inside the archive.

## Organizer drafts and native annotations

- `GET/PUT/DELETE /documents/{id}/organizer-draft` stores the ordered page plan
  and source document ids. Drafts are owner-scoped and validated against the
  caller's documents.
- Native annotations are returned in the document analysis (`annotations[]`).
  `delete_annotations` removes selected non-widget annotations; form widgets must
  be flattened with the form tool instead. The original file is preserved.

For `add_annotations`, coordinates are PDF user-space points. Each item may
include an existing zero-based `index` to update a square (`type: square`) or
text note (`type: text`) on the same page. This preserves the annotation
reference and saves a new document version. Without `index` the item adds a
new annotation. Widgets are protected from annotation editing and deletion.

PDF/A job results report conversion and validation independently. Validation
can be `passed`, `failed`, `unavailable` or `timed_out`. A converted output
with no independent pass should not be treated as conforming.

## Pagination and filtering

`GET /documents` supports `q`, `folder`, `tag`, `favorite`, `sort`, `status`,
`page`, `limit`. `GET /jobs` supports `status`, `page`, `limit`.

## Drafts and trash

- `GET /drafts` — owner-scoped draft summaries.
- `GET /documents/{id}/drafts` — drafts linked to one document.
- `POST /documents/{id}/drafts` — create a draft with `{name, payload, page_count}`.
- `GET /drafts/{id}` — full draft payload.
- `PATCH /drafts/{id}` — update with `{version, payload?, page_count?, name?}`; a
  stale version returns `409 draft_conflict`.
- `POST /drafts/{id}/duplicate` — copy a draft.
- `DELETE /drafts/{id}` — delete a draft.
- `DELETE /documents/{id}` — move a document to trash (the row and files remain).
- `POST /documents/{id}/restore` — restore from trash.
- `DELETE /documents/{id}/permanent` — permanently remove a trashed document.
- `POST /documents/trash/empty` — permanently remove all trashed documents for
  the current user.
- `GET /documents?trash=true` — list only trashed documents.

Draft payloads are bounded by `max_draft_bytes` (8 MiB) and
`max_editor_drafts` (20), validated for object types, coordinates and embedded
image sizes. Drafts are owner-scoped and cascade with the source document or
account.

## Administration

All `/admin/*` endpoints require an authenticated browser session with the
`admin` role. API tokens are rejected. Admin dashboards do not provide document
content browsing.
