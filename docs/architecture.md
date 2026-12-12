# Architecture

## Overview

DocForge is a modular monolith with two processes and one shared C++ core:

1. `docforge-api` — Drogon HTTP API, sessions, CSRF, document lifecycle, job
   creation, administration, transactional email outbox and maintenance timers.
2. `docforge-worker` — bounded job execution and subprocess isolation.

PostgreSQL is the system of record and durable queue. Files live in a private
sharded filesystem. The React SPA is served by NGINX; both processes bind only to
loopback or use a Unix socket.

```mermaid
flowchart TB
  subgraph Edge
    CF[Cloudflare] --> N[NGINX]
    N --> SPA[React build]
    N -->|/api /health| API
  end
  subgraph Application
    API[Drogon API]
    WORKER[Worker threads x2]
    DB[(PostgreSQL)]
    STORE[(Private storage)]
  end
  API --> DB
  API --> STORE
  WORKER -->|claim jobs| DB
  WORKER --> STORE
  WORKER -->|fixed argv| TOOLS[qpdf / Poppler / GS / Tesseract / OCRmyPDF / LibreOffice / Python helpers]
```

## Backend core

- `core/config` — environment parsing and validation; fails closed on missing
  session/encryption secrets in production.
- `core/db` — synchronous libpqxx pool, UTC timezone, statement and idle
  transaction timeouts. A pool lease is always returned even on failure.
- `core/auth` — Argon2id hashing, sessions, CSRF synchronizer tokens, API tokens,
  TOTP, security-event logging, bootstrap administrator.
- `core/storage` — private sharded objects, atomic imports, thumbnails, per-job
  directories and cleanup. Keys are validated against traversal.
- `core/documents` — upload validation, quota enforcement under a user row lock,
  metadata/tags/folders, analysis state, version lineage, deletion and expiry
  cleanup.
- `core/page_plan` — validated multi-source page plans, rotations, blank-page
  dimensions and four-side crop margins for the organizer.
- `core/workflow_spec` — explicit workflow/batch capability catalog and plan
  simulation (modes, input counts, operation budget).
- `core/workflows` — owner-scoped saved workflow definitions.
- `core/jobs` — durable queue, per-user active limits, encrypted job secrets,
  claim/heartbeat/succeed/fail/cancel, stale-worker recovery, expiry.
- `core/mailer` — Resend delivery with a persistent outbox, retries and status.
- `core/zip` — minimal store-only ZIP writer used for already-compressed outputs
  and bundles.

HTTP routes are registered with small synchronous wrappers. Drogon I/O threads
only perform short local database queries and file streaming; all document work
is delegated to the worker. Client IPs come from `X-Real-IP` set by NGINX, and
only the loopback listener is reachable from the host.

## Data model

| Table | Purpose |
| --- | --- |
| `users` | identity, role, status, verification, Argon2id hash, encrypted TOTP secret, quota |
| `sessions` | hashed session token, hashed CSRF token, pending-MFA flag, expiry, revocation |
| `auth_tokens` | single-use email verification and password reset tokens (hashed) |
| `invitations` | email-bound invitation tokens (hashed), issuer, expiry |
| `api_tokens` | hashed bearer tokens, prefix, scopes, revocation |
| `documents` | ownership, storage key, size/hash, page count, analysis JSONB, status, tags, trash timestamp, source job, expiry |
| `editor_drafts` | owner/document-scoped editable overlay payloads, page count, optimistic version, timestamps |
| `folders` | per-owner folders |
| `jobs` | kind, params, status, progress, inputs/outputs, result, cancellation, timestamps |
| `job_secrets` | transient AES-GCM encrypted document passwords, deleted when claimed |
| `settings` | runtime limits and feature flags |
| `email_outbox` | queued transactional email if Resend is configured |
| `security_events` / `audit_log` | security and administrative history |

## Document lifecycle

1. The API streams a multipart upload into a private temporary directory.
2. Magic bytes are inspected (libmagic plus explicit header checks); MIME,
   extension, size, image dimensions and quota are validated.
3. The file is imported atomically under a random key and a row is inserted with
   status `processing`.
4. An internal `analyze` job is queued.
5. The worker validates PDF structure with qpdf, extracts page count/metadata/
   forms/signatures (pikepdf + pdfsig), enforces page limits, renders a thumbnail
   and marks the document `ready` or `error`.
6. User jobs require `ready` inputs. A failed analysis marks the document as
   failed instead of leaving it stuck in processing.

### Versions and the page organizer

Derived outputs store the first input in `documents.parent_id` and the creating
job in `source_job_id`. `GET /documents/{id}/versions` walks this owner-scoped
relationship to the root and lists the descendants. It is a practical lineage
view, not an immutable snapshot store.

The organizer accepts one ordered plan and one output. The plan may reference up
to twenty owner-authorized PDFs. The worker validates each source page against
the current page count, builds the new PDF with pikepdf (copying, duplicating and
inserting blank pages), applies per-page rotation and four-side crop boxes, then
validates the resulting PDF with qpdf before registering it. Persistent organizer
drafts are stored separately and never modify the source documents.

### Workflows and batch

A saved workflow is a validated ordered list of supported operations. Execution
snapshots the definition into a single `workflow` job. Each step runs in a
sub-context with the same attempt lease, a bounded progress slice and a private
job directory. `each` steps run once per current document; `combined` steps run
once over the current set. Intermediate files are never imported into the
library; only final outputs are registered as documents. A failure names the
step and leaves already-completed steps in the result.

Batch processing uses the same step execution primitives but runs exactly one
operation independently per selected document. It bounds inputs to ten and
continues after a per-document failure, returning partial-success details and
registering only successful outputs.

### Conversion, archival and outline tools

`pdf_to_docx.py` uses LibreOffice to reconstruct editable DOCX. Text-first mode
builds clean HTML paragraphs with page breaks before conversion; layout mode uses
LibreOffice's PDF import and is explicitly best-effort. `tables.py` detects
aligned text columns with `pdftotext -layout` and writes CSV or a minimal OOXML
workbook with one sheet per table; values are inline strings and formula-like
values are prefixed. `pdfa.py` converts with Ghostscript and validates with the
project-scoped veraPDF CLI, reporting conversion and validation separately.
`annotations.py` creates/deletes native annotations and `outline.py` replaces the
bookmark tree with validated page destinations.

### Editor object model

The editor stores normalized overlay objects inside persistent drafts. Objects may
carry a flat `groupId`, `locked`, `hidden`, `rotation`, text formatting,
background/border and aspect-lock fields. Group movement and resizing operate on
the selected object set; export writes only visible objects. The object model is
still overlay-based and does not rewrite the PDF's original text.

### Bilingual public rendering

The Vite build generates static English and Romanian tool pages with canonical
URLs, reciprocal hreflang, x-default, localized JSON-LD and visible fallback
content. A small external script removes the fallback when the SPA starts, avoiding
a permanent duplicate. Authenticated pages are lazy-loaded so PDF.js, the editor,
administration and dashboard code are not in the public initial bundle.

### Production-like CI

CI builds the static site, starts an isolated NGINX configuration with an API
proxy, and runs Playwright against it. The job checks direct route serving, MIME
types, noindex/index headers, static fallback, bilingual pages and the API proxy;
Vite Preview is no longer the sole serving path.

### Form processing

`secure.py` resolves hierarchical AcroForm fields, validates read-only, required,
maximum-length and choice constraints, sets typed values, and generates
appearance streams with an embedded DejaVu Sans font. Flattening generates those
appearances, converts widget annotations into page content, removes AcroForm
interactivity and preserves non-widget annotations where the library supports it.
The original document is never modified.

### Versions

Every document has a stable version group and a monotonic version number. Derived
outputs join the parent group and record the operation that produced them.
Restoration copies a historical file into a new version; duplication creates a new
independent group. The configured per-group retention trashes old versions rather
than deleting them immediately.

## Job lifecycle

```mermaid
stateDiagram-v2
  [*] --> queued
  queued --> running: claim (SKIP LOCKED)
  queued --> canceled: cancel
  running --> succeeded: commit outputs and completion
  running --> failed: processing error / timeout
  running --> canceled: user cancellation
  running --> queued: worker lost / shutdown (retryable)
  failed --> [*]
  canceled --> [*]
  succeeded --> [*]
```

- Claiming increments `attempt`, creates a unique `lease_id` and timestamps the
  attempt; `max_attempts` defaults to 2. Heartbeats and finalization are
  lease-checked, so a stale attempt cannot complete a newer attempt.
- Output files have a lease-specific manifest recorded before the worker
  copies or moves files into private storage. A shared filesystem lock
  prevents reconciliation from racing an in-progress file publication.
- Every running job has a heartbeat thread. Startup recovery requeues jobs whose
  heartbeat is older than twice the job timeout, or fails them if attempts are
  exhausted.
- Each job has an independent temporary directory, a 300 s default deadline, and
  `run_process` enforces per-subprocess timeouts, 3 GiB virtual address space, 1 GiB file
  size, 512 file descriptors and a sanitized environment.
- Processes are started in a new session; timeouts and cancellations kill the
  process group.
- Finalization locks the owner and current attempt, checks aggregate quota,
  registers the ready document rows and commits the output IDs and status
  together. It removes the manifest in that same transaction. Temporary
  inputs still produce temporary outputs.
- Reconciliation waits for PostgreSQL and checks that the exact manifest's
  attempt has ended before removing staged files. This covers worker exits
  and lost database acknowledgments. A completed batch can include results
  from successful inputs and a report of per-input failures.

## Processing adapters

| Function | Tool |
| --- | --- |
| page merge/split/rotate/reverse/ranges/encryption check | qpdf |
| metadata, signatures, page counts, rendering, text, images | Poppler (`pdfinfo`, `pdfsig`, `pdftoppm`, `pdftotext`, `pdfimages`) |
| compression and PDF validation | Ghostscript, qpdf |
| OCR | OCRmyPDF + Tesseract (`ron`, `eng`) |
| office conversion | LibreOffice headless with a per-job profile |
| image → PDF | img2pdf |
| overlay, redaction, sanitization, encryption, forms | Python helpers with pikepdf, ReportLab and Pillow |
| comparison | Poppler text extraction + Python `difflib` |
| archives | Info-ZIP for extracted images, internal store-only ZIP for bundles |

No shell is used. Arguments are arrays of strings built from validated internal
paths and numeric ranges.

## Viewer and editor coordinates

The viewer uses PDF.js with a text layer and links. Pages are lazily rendered by
`IntersectionObserver`; thumbnails are also lazy. The editor displays the
rotation-flattened page and stores overlays in normalized coordinates relative to
the visual page (origin top-left). Export first runs `qpdf --flatten-rotation`,
then renders overlays against the visible CropBox intersected with the MediaBox
and inserts them with pikepdf. Native annotation rectangles use the inverse
PDF.js viewport transform, including rotation and a non-zero box origin. Text uses DejaVu fonts to cover Romanian diacritics. Export always
creates a new PDF.

## Isolation

The production worker runs under systemd with `PrivateNetwork=true`,
`ProtectSystem=strict`, `ProtectHome=true`, `NoNewPrivileges`, `PrivateTmp`,
resource limits and a dedicated unprivileged account. The API has no document
tools installed in its own code path. AppArmor's stock `qpdf` and `gs` profiles
are extended by project-scoped local rules for `/var/lib/docforge/**`; this is
documented in the deployment report.

## Failure handling

- Database errors surface as generic 5xx responses; internal details are logged
  without secrets or document contents.
- Worker jobs log tool exit codes and sanitized stderr to the journal, while users
  receive stable error codes.
- Orphaned files are avoided by importing outputs only after successful
  processing and removing registered outputs on failure.
- Expired documents, trash, jobs, drafts, sessions, email, invitations and
  bundles are cleaned by bounded maintenance timers. Trashed documents are
  restorable until `trash_retention_days`.
