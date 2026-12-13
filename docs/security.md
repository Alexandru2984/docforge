# Security model, threat model and audit

## Scope and assets

DocForge is a public-facing document processor. Assets:

- user credentials, sessions, CSRF tokens, API tokens, TOTP secrets;
- uploaded documents, generated outputs, thumbnails and extracted text;
- document passwords supplied for encryption/decryption jobs;
- database and filesystem contents;
- host integrity of the shared VPS (other applications must remain unaffected).

## Trust boundaries

1. **Browser → Cloudflare → NGINX.** TLS terminates at Cloudflare; origin access
   is restricted by the existing Cloudflare-origin guard. NGINX trusts
   `X-Real-IP` only from that controlled boundary and replaces forwarding headers.
2. **NGINX → API.** The Drogon API listens on `127.0.0.1:18100` only. It never
   serves the public internet directly.
3. **API → PostgreSQL / private storage.** Runtime DB role has DML-only rights.
4. **Worker → external document tools.** Untrusted bytes cross into parsers
   (qpdf, Poppler, Ghostscript, Tesseract, OCRmyPDF, LibreOffice, pikepdf).
5. **Worker → network.** Production worker has a private network namespace and no
   outbound access.

## Threat model (selected)

| Threat | Mitigation |
| --- | --- |
| Stolen session cookie | HttpOnly, Secure, SameSite=Lax, hashed server-side token, expiry, revocation, session rotation at login |
| CSRF | Per-session synchronizer token derived with HMAC; required on mutating cookie requests; Origin check; SameSite |
| Credential stuffing | Argon2id (64 MiB, t=3, p=2), generic errors, per-IP/per-email limits, NGINX rate limit, security events |
| Password guessing after DB leak | Argon2id only; TOTP secrets and transient document passwords encrypted with AES-256-GCM |
| Cross-user document access | Every document/job/folder query includes owner id; admin role does not grant document browsing |
| Path traversal / arbitrary write | Random UUID storage keys, key validation, per-job directories, no client-controlled paths |
| Command injection | No shell; fixed argv; sanitized filenames; numeric/page-spec validation; helper JSON via stdin |
| Malicious PDF/image/office parser exploit | Unprivileged worker, systemd hardening, private network, AppArmor, rlimits, timeouts, bounded outputs |
| Decompression or image bombs | Upload size, page count, pixel count, OCR page limit, subprocess memory/file limits |
| Storage exhaustion | Per-user quota, per-request limits, quotas checked under lock, expiry cleanup, bounded queue |
| Privilege escalation | `NoNewPrivileges`, `ProtectSystem=strict`, `ProtectHome`, private tmp, no root process, no Docker socket |
| SSRF | No URL fetching; office conversion runs without network; no remote HTML rendering |
| XSS | React escaping, no `dangerouslySetInnerHTML`, CSP `script-src 'self'`, API JSON CSP `default-src 'none'` |
| Clickjacking | `frame-ancestors 'none'`, `X-Frame-Options: DENY` |
| Secret exposure in logs | No passwords/tokens/document contents; sanitized errors; journald access restricted |
| Signed-document tampering | Signature detection with pdfsig/qpdf; explicit confirmation required before transformations; originals unchanged |
| False redaction | Area redaction rasterizes affected pages, removes text layer, sanitizes metadata, optional term verification fails the job if text remains |
| ZIP abuse | Only server-generated ZIPs; no archive upload/extraction |
| API token leakage | Hashed storage, prefix only, revocation, scoped actions, no account/admin access |
| Draft cross-user access | Owner-scoped queries, document ownership check, cascade on document/account deletion |
| Stale worker overwrites | Attempt-scoped heartbeat and finalization; cleanup limited to exact file manifests for abandoned attempts |
| Accidental permanent deletion | Normal deletion moves to trash; permanent deletion is a separate explicit action |
| Supply-chain | Pinned package lockfile, dependency review workflow, explicit third-party licence inventory |

## Authentication and authorization controls

- Argon2id via libargon2; minimum 12-character passwords with basic strength checks.
- Sessions expire after 14 days; all sessions are revoked on password reset,
  account disable or explicit revocation.
- TOTP (RFC 6238, SHA-1/6 digits/30 s window ±1) available to every user. TOTP
  secrets are encrypted at rest. A code is accepted at most once (the last used
  time step is stored). Starting setup requires the account password; disabling
  requires the password and a current code or a recovery code.
- Second-factor attempts are limited per IP, per account (10 per 15 minutes)
  and per pending session (5, then the session is revoked). Pending sessions
  expire after ten minutes and are replaced by a new session on success.
- Ten single-use recovery codes are issued on enrollment, stored as keyed
  hashes and can be regenerated with a password and a code.
- Password re-verification (password change, 2FA changes, account deletion,
  data export) is limited to 10 attempts per 15 minutes per account. A wrong
  confirmation password does not end the session.
- A completed password reset also revokes all API tokens.
- API tokens are bearer-only for document/job endpoints; profile, session,
  security, account and admin endpoints reject bearer credentials.
- Folder changes require document write scope, workflow validation requires
  document read scope, and job downloads honor the document's trash state.
- Email verification and reset tokens are 32 random bytes, stored hashed,
  single-use and time-limited.
- Invitations are email-bound, hashed, single-use, expire after seven days and
  auto-verify the invited email.
- Ownership checks are server-side for reads, writes, downloads, job inputs and
  outputs.

## Upload and processing validation

- `libmagic` plus explicit `%PDF-`/PNG/JPEG/WebP detection; ZIP-based OOXML/ODF
  classification by content.
- Allowlist of MIME types; client MIME and filename are not trusted.
- 100 MiB per file, 250 MiB per request, 20 files per request by default.
- 2000 pages, 50 MP images, 2 GiB quota per user by default.
- Filenames sanitized; storage names random.
- PDF analysis enforces page count, qpdf structural validation and signature
  inventory before a document becomes usable.
- Tool calls have per-command and overall job deadlines, kill process groups, cap
  file size/address space and use a sanitized environment.
- LibreOffice runs with an isolated per-job profile and no network namespace in
  production.

## Web and infrastructure controls

- CSP: `default-src 'self'`, no inline scripts, `object-src 'none'`,
  `frame-ancestors 'none'`, worker limited to self/blob for PDF.js.
- HSTS, `nosniff`, `X-Frame-Options: DENY`, `Referrer-Policy: no-referrer`,
  restrictive `Permissions-Policy`, `Cross-Origin-Opener-Policy: same-origin`
  and `Cross-Origin-Resource-Policy: same-origin` (`cross-origin` only for
  social preview images and icons). HSTS preload is not submitted.
- API and private content: `Cache-Control: no-store`, `X-Robots-Tag: noindex`.
- NGINX origin guard rejects direct public origin access; upload body limits and
  separate auth/API rate limits.
- Database passwords are kept in root-only migration configuration; runtime uses
  a dedicated peer-auth role.
- Secrets are not committed; `.env.example` contains placeholders only.

## Security review performed

### Static and manual review

- Reviewed every route for ownership/authorization, CSRF and rate limiting.
- Reviewed SQL for parameterization; all user input is bound as parameters.
- Reviewed subprocess construction; no `system()`, `popen()` or shell strings for
  document operations.
- Reviewed storage paths for traversal and checksum/size handling.
- Reviewed React for unsafe HTML injection; none.
- Reviewed secret logging and error surfaces.
- Checked dependency inventory and licences.

### Dynamic checks

- Unit tests cover page-spec parsing, filename sanitization, AES-GCM round-trip,
  magic-byte detection, timestamps and ZIP output.
- AddressSanitizer/UndefinedBehaviorSanitizer worker build was run; the only
  finding was a libpqxx 7.10 static-destruction double free at process exit,
  unrelated to DocForge memory handling. Clean shutdown now calls `_exit(0)`
  after all work is flushed, avoiding a misleading core dump.
- Production E2E tests exercise login, upload, analysis, viewer, compression,
  editor export, redaction with term verification, and cleanup.
- Redaction test verifies that the secret term is absent from the exported PDF
  text layer.
- Signature fixtures were generated with a self-signed test certificate; DocForge
  extracted the signer, verification status and correctly required explicit
  confirmation before compression.

### Issues found and fixed during development

| Issue | Impact | Fix |
| --- | --- | --- |
| Unscheduled `++index` in pagination SQL | LIMIT/OFFSET swapped, list returned zero rows | Separate index variables; `::int` casts |
| Signature form field stringified raw CMS bytes | NUL made analysis JSON invalid, document stuck | Strip binary from field values; global JSON NUL sanitization |
| Worker thread lambda captured a loop-local string by reference | Garbage DB parameter / heap corruption | Capture worker id by value |
| Filename extension detection rejected names with spaces | Outputs named `.pdf.pdf` | Extension detection by suffix length only |
| qpdf/gs AppArmor profiles denied storage access | All structural operations failed | Project-scoped local AppArmor rules for `/var/lib/docforge/**` |
| libpqxx static destructor double free | Core dump on clean stop | `_exit(0)` after flush at normal shutdown |
| Encrypted document output lacked `encrypted` analysis | Decrypt preflight rejected its own output | Detect encryption for generated PDFs |
| Redaction canvas intercepted pointer events | UI could not add redaction areas | Canvas made pointer-transparent |
| Encrypted PDFs were not viewable | Missing password-protected viewer support | Render through PDF.js password dialog |
| Temporary outputs used upload TTL | Outputs expired too early | Separate output retention setting |
| Array columns cast with `::text` instead of JSON | API token scopes empty and tags unreadable | Use `to_json(array)::text` |

## Residual risks and limitations

- Signature **trust** is not evaluated. `pdfsig -nocert` verifies cryptographic
  integrity and reports signer identity, but DocForge does not build trust chains,
  check revocation reliably, or claim qualified/eIDAS status. Do not present its
  output as legal qualification.
- Server-side PDF signing is not implemented.
- PDF parser/tool vulnerabilities remain a risk even with isolation. Keep qpdf,
  Poppler, Ghostscript, Tesseract, OCRmyPDF, LibreOffice and Python packages
  patched.
- Redacted pages are rasterized; non-redacted pages keep their structure and
  annotations. Metadata is sanitized unless the user explicitly chooses otherwise.
- Backups and storage snapshots may retain pre-redaction or deleted content.
  Secure deletion cannot be guaranteed on SSDs, copy-on-write filesystems or
  remote backups.
- Email delivery depends on Resend and a verified sender. Without it, password
  reset and verification email cannot reach users; admin-generated links are a
  manual fallback.
- No automated malware scanning is performed. ClamAV is present on the host but
  not integrated; add a bounded scan stage if the threat model requires it.
- In-memory rate limits are per API process. A multi-process deployment would need
  a shared limiter.
- Administrative users can read audit metadata but not document contents by
  default. A database administrator inevitably has infrastructure-level access.
- Dependencies are installed from the distribution; the exact patch level is
  recorded in the implementation report.

## Reporting

See [SECURITY.md](../SECURITY.md). Never include real documents or secrets in a
report.

## Workflow, batch and version authorization

- Workflows are owner-scoped rows; every read, update, duplicate and run checks
  the authenticated owner.
- Workflow definitions are snapshotted into the job. The API and worker reject
  unsupported step kinds, unsafe parameter names, excessive step/operation counts
  and incompatible each/combined modes. No shell commands or arbitrary paths are
  accepted.
- Batch and workflow jobs use the existing attempt lease, heartbeat, cancellation
  and output-registration rules; stale attempts cannot finalize newer attempts.
- Version lineage, restore and duplicate queries include the owner id. Restoring
  creates a new version and never overwrites later history.
- Organizer drafts are owner/document scoped and validated against the caller's
  documents and page plan limits.

## Form and annotation handling

- Form values are validated against actual field types, read-only/required flags,
  choice options and maximum lengths. Unknown fields are rejected rather than
  silently ignored.
- Appearance generation uses an embedded local font and does not fetch remote
  fonts or resources. PDF JavaScript is never executed.
- Flattening removes form interactivity; non-widget annotations are preserved
  where the PDF library supports it. It is not a signature, certification or
  redaction operation.
- Native annotation deletion only accepts non-widget annotations and is
  confirmed through the normal signed-document warning path.

## Conversion and validation subprocesses

- PDF→DOCX, table extraction, PDF/A and outline/annotation rewriting run in the
  isolated worker with fixed argv, timeouts, output validation and temporary
  directories. LibreOffice and Ghostscript never receive shell input.
- veraPDF is a project-scoped Java CLI invoked with a bounded heap; the worker
  subprocess virtual-address limit is 3 GiB while the systemd cgroup continues to
  bound physical memory.
- Table exports write document-derived values as inline strings and prefix
  formula-like values so spreadsheet cells are not executed as formulas.
- Native annotation creation validates page bounds, types, colours, opacity and
  text lengths. Bookmark destinations are validated against the page count.
- The command palette only queries the authenticated user's documents through the
  existing API; it does not introduce a separate search index or cross-user reads.

## Editor, SEO and CI controls

- Editor group/lock/visibility metadata is owner-scoped server draft data; export
  omits hidden objects and preserves the source PDF.
- Public SEO route content is generated from reviewed static data. Private `/app`,
  auth and API routes remain noindex at the edge; indexing is not used as access
  control.
- The static fallback contains only public marketing/tool content and is removed by
  an external same-origin script; it never contains documents, tokens or API data.
- CI uses an isolated NGINX config and synthetic account; no production credentials
  are required. Security headers, MIME types and noindex behavior are checked on
  the isolated server.
- axe-core checks cover serious/critical WCAG A/AA automation findings on public
  and core authenticated pages; passing automated checks is not a WCAG certification.

## Stabilization controls

Password reset consumes the token, changes the password and revokes browser
sessions in one transaction. Other outstanding reset links are invalidated.
Starting enrollment cannot overwrite an active TOTP secret. To start over
with an active factor, use the password-protected removal flow.
The worker checks the lease before registering outputs and honors accepted
cancellation during finalization. See the [independent review](independent-review.md)
for coverage and remaining output-publication risks.

## Sharing, in-browser tools and data export

- Share links carry a 256-bit random token in the URL fragment (`/s#token`), so
  it is not sent in requests for the page, logged by NGINX or leaked through
  `Referer`. The database stores only its SHA-256 hash. The token is sent to
  the API in a POST body.
- Links are owner-scoped, expire (1 hour to 30 days), can be revoked, can
  require a password (Argon2id) and can cap downloads; the download counter is
  incremented atomically with the limit check. Unknown, revoked, trashed and
  disabled-account links all return the same `404 share_not_found`.
- Public lookups and downloads are rate limited per IP; password attempts are
  limited per link (20 per 15 minutes) and per IP (40 per 15 minutes). Each
  account can hold at most 100 active links and create 30 per hour. The
  `sharing` feature flag disables creation and public access at once.
- The share page is `noindex` and is excluded in `robots.txt`.
- In-browser tools process files with pdf-lib inside the page; nothing is
  uploaded. Inputs are bounded (100 MiB per file, 250 MiB total, 20 files, 50
  images, 40 megapixels per image). Page-removing operations copy kept pages
  into a new document so removed content is not carried over. Encrypted PDFs
  are rejected.
- Account data export requires a browser session and the account password, is
  limited to 5 per hour and contains metadata only: no file contents, password,
  TOTP secret, token or storage key hashes.

## Backup confidentiality

- Local backups remain 0700 and include secret-bearing configuration. Offsite
  copies use the existing encrypted rclone crypt remote under the DocForge-scoped
  prefix. The rclone configuration is read from the interactive account and is
  not copied into the repository or logs.
- The backup status file is root:docforge 0640 and exposes only timestamps,
  counts, sizes, status and paths, never document contents or credentials.

