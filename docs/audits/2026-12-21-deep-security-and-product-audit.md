# Deep Security and Product Audit — 2026-12-21

- **Scope:** Full repository (`backend/src/`, `tools/`, `scripts/`, `migrations/`, `deploy/`, `frontend/`, `.github/workflows/ci.yml`) and read-only inspection of live service status (`docforge-api`, `docforge-worker`, `nginx`, `cloudflared`).
- **Revision audited:** `628fce4` (`main`, DocForge 2.1.0). Live production (`https://docforge.micutu.com`) was observed running **2.0.0**; `/etc/nginx/sites-available/docforge.micutu.com` lacks the 2.1.0 `/manifest.webmanifest` and `/s` locations.
- **Method:** Manual source review of backend C++ API/core/worker, all 20 Python helpers, 5 operational scripts, 9 SQL migrations, NGINX/systemd deployment configs, and the entire React/TypeScript frontend (including SEO scripts, manifest, PDF.js configuration, and i18n parity).
- **Limitations:** No live exploitation against production. All fixes are verified against isolated builds, unit/helper tests, and loopback-only services.

## Summary of Critical & High Findings

| ID | Severity | Component | Finding |
| --- | --- | --- | --- |
| B-01 | Critical | `tools/redact.py:93-137` | Duplicate page entries overwrite prior redactions (silently leaving earlier boxes unredacted). |
| B-02 | High | `tools/redact.py:60-76,140-143` | Sanitization misses `/Outlines`, `/OCProperties`, `/Threads`, `/Thumb`, page `/AA`, `/FileAttachment` and `/Widget` annotations; term verification uses raw substring matching. |
| B-03 | High | `tools/redact.py:95-132` | Silent skip on invalid entries, NaN coordinate bypass (returns `ok: true` without redacting), and downward pixel truncation (`int()` instead of `floor`/`ceil`). |
| B-04 | High | `tools/redact.py:114-118`, `tools/blankpages.py:49-65` | `pdftoppm` invoked without `-scale-to` hard cap (gigapixel disk/RAM bomb on oversized `/MediaBox`); Pillow warning threshold (50 MP) doesn't raise until 100 MP. |
| B-05 | High | `tools/overlay.py:176-214` | Missing `Image.MAX_IMAGE_PIXELS`, base64 decoded before length check, no format allowlist, silent drop of image errors. |
| B-06 | High | `tools/attachments.py:28-36`, `tools/pdfinspect.py:402` | Unbounded FlateDecode reads on embedded attachments and XMP `/Metadata` (decompression bombs). |
| B-07 | High | `tools/tables.py:86-194`, `tools/pdf_to_docx.py:42-55` | Page ranges allocated before bounds validation (`1-100000000` OOM); XLSX builder allows 40M cells in RAM. |
| B-08 | High | `scripts/backup.sh:58-75` | Root-owned predictable temp file (`$STATUS_FILE.tmp.$$`) in potentially service-writable directory (symlink race). |
| B-09 | High | `scripts/provision-db.sh:28,34-38` | Owner DB password exposed in `psql -v` command-line `argv`; hardcodes database name `docforge` instead of `$DB_NAME`. |
| B-10 | High | `tools/organize.py:51-55` | Blank page fallback treats PDF points as millimeters and multiplies by `MM` again (2.83× oversized pages). |
| B-11 | High | `tools/overlay.py:325-333` | Overlays ignore effective `/Rotate` (misplaced/stretched overlays on rotated pages) and leak sibling temp files on error. |
| B-12 | High | `backend/src/worker/processors.cc:1032` | LibreOffice conversion lacks hardened `registrymodifications.xcu` blocking macros and external `file://` links. |
| B-13 | High | `backend/src/worker/processors.cc:1558` | `visual-comparison.html` stored as `text/html` document; download responses must enforce `Content-Disposition: attachment` and strict HTML report CSP. |
| F-01 | High | `frontend/src/pages/AdminPage.tsx:188-194,579-592` | Double-multiplication bug squares `max_upload_bytes` / `user_quota_bytes` by `1024 * 1024` a second time on save. |
| F-02 | Critical | `frontend/src/pages/EditorPage.tsx:1293-1296,1679-1713` | Freehand `ink` drawing collapses to a 2-point line and renders absolute page coords inside a box-relative div; resizing doesn't scale `x2`/`y2`/`points`. |
| F-03 | Medium | `frontend/src/pages/EditorPage.tsx:1337-1354,1778-1785` | Unvalidated `dataUrl` renders arbitrary image schemes (tracking pixel / SVG). |
| F-04 | Medium | `frontend/src/pages/BookmarksPage.tsx:161`, `AnnotationsPage.tsx:240` | Hardcoded `confirm_signatures: true` bypasses explicit signature-invalidation consent. |
| F-05 | High | `frontend/src/pages/EditorPage.tsx:1534,1631` | Cannot navigate past page 1 on mobile/tablet (`<1024px`). |
| F-06 | High | `frontend/src/pages/OrganizePage.tsx:171-175` | PDF.js `PDFDocumentProxy` instances leak on unmount (empty effect deps). |
| F-07 | High | `frontend/src/pages/ToolsPage.tsx:112-117` | Workspace `/app/tools` links exit to public SEO pages instead of `/app/tools/:kind`. |
| F-08 | High | `frontend/src/components/pdf-viewer.tsx:244,548,938` | `fit="width"` clips pages when sidebar is open; search highlights never clear when query is emptied. |
| F-09 | High | `frontend/src/pages/ComparePage.tsx:171-176,251-255` | ResizeObserver assumes 2 columns on stacked mobile and detaches on mode switch; `OverlayCompare` lacks active guard and error state. |

## Additional Medium & Low Findings

### Backend C++ & Deployment
- `routes_shares.cc`: `body_field` calls `req->getParameter()` (can accept URL query tokens into access logs); missing `req` in `newFileResponse` (no Range support); missing `share_revoked` security event; missing `public/shares/*` rate-limit block in NGINX.
- `routes_auth.cc` / `auth.cc`: `authenticate_session_only` omits `status='active'` check; non-atomic MFA session revocation race; unbounded password length before Argon2 on `/auth/login`; invite consumption race (no `FOR UPDATE` + `used_at IS NULL`); `display_name`/`folder`/`api_token` names filtered through `sanitize_filename` (strips valid punctuation); `login-email` lockout DoS risk; missing `x-csrf-token` check on `/auth/totp/verify`.
- `routes_drafts.cc` / `drafts.cc`: `data:image/svg+xml` passes `starts_with("data:image/")`; non-finite/unbounded geometry fields; loose `std::stoi` page key parsing; `PATCH` quota double-counts existing draft; `duplicate` skips quota check; `page_count` unclamped on `PATCH`; `value.resize(120)` splits UTF-8.
- `routes_jobs.cc` / `routes_workflows.cc` / `workflows.cc` / `jobs.cc`: `settings.features` flags never enforced on job/batch/workflow creation or worker execution; `editor_export` skips overlay validation; user-supplied `timeout_seconds` should be ignored on public jobs; missing `is_uuid` checks across routes; `workflows.cc:duplicate` splits UTF-8; `job_secrets` retained until periodic cleanup instead of deleted immediately on terminal state.
- `routes_docs.cc` / `documents.cc`: `stats/overview` and `GET /folders` count trashed documents; non-UUID `folder` query filter silently returns all docs; `validate_organizer_payload` doesn't check non-trashed PDF; `/text` doesn't validate UTF-8; TIFF pixel dimensions unchecked.
- `routes_admin.cc`: `admin/users` `ILIKE` lacks escaping (`%`, `_`, `\`); missing `is_uuid` checks; `admin/audit` hides stored `ip` and `detail`; `max_draft_bytes`/`max_editor_drafts`/`max_workflows`/`trash_retention_days` absent from `validate_setting`.
- `worker/processors.cc`: `do_extract_attachments` and `do_extract_tables` should verify resolved output paths stay within their job subdirectories (regular files, no symlinks); `do_extract_images` count uncapped; `std::stoi` uncaught in `do_page_operation`; `do_watermark`/`do_page_numbers` color unvalidated.
- `core/util.cc` / `core/zip.cc`: BiDi override chars and `;` not stripped by `sanitize_filename`; PNG dims parsed as signed `int`; `parse_page_selection` throws raw `std::stoi` exceptions; `is_utf8` accepts overlong/surrogate sequences; `create_zip` should sanitize entry names and guard archive size `< 4 GiB`.
- `deploy/nginx-docforge.conf` / `nginx-ci.conf`: unused `docforge_upload` zone; auth regex misses `public/shares/*`, `totp/(setup|enable|disable|recovery-codes)`, `change-password`, `export`; inconsistent `proxy_set_header` / `proxy_hide_header`; `nginx-ci.conf` lacks `manifest.webmanifest` MIME and CORP.

### Python Helpers, Scripts & Migrations
- `tools/secure.py`: unselected checkbox/radio `/Yes` appearance drawn unchecked; `/AP /N` `.keys()` without `Dictionary` check; `flatten_forms` invalidates `/Sig` without warning; `metadata=False` leaves encrypted PDF metadata plaintext; `sanitize` misses page `/AA`, `/Thumb`, `/OCProperties`, `/StructTreeRoot`, `/Dests`, `/Threads`, `/PageLabels`, `/Collection`, `/URI`, `/FileAttachment`, action JS/Launch; invalid `/V` Name injection; string `"false"` truthy bug; font duplication bloat; `pdf_date()`, `/MaxLen`, `/TI`, `abs()` rect, required-field `0` vs `""`.
- `tools/pdfinspect.py`: DAG exponential traversal in `collect_fields`/`collect_outline`/`collect_signatures`; `pdf.is_linearized` wrong; `has_javascript` false positives/negatives; XMP regex misses valid XML; unbounded/unfiltered fields (`attachments`, `icc_profiles`, `fonts`, `color_spaces`, `metadata`).
- `tools/tables.py`: fragile `Pages:` split; N× `pdftotext` invocations; illegal XML 1.0 chars corrupt XLSX; unbounded `preview` overflows 64 KiB stdout buffer; CSV `\n`/leading whitespace injection edge cases.
- `tools/pdf_to_docx.py`: unhardened LibreOffice profile + unencoded `file://`; missing `-l ron+eng` in OCR mode; weak `validate_docx()`.
- `tools/pdfa.py`: missing `-dSAFER` and `--`; text-matching veraPDF instead of structured XML/JSON; missing `OutputIntent`/GS warning reporting; duplicate JVM startup.
- `tools/attachments.py`: bidi chars, UTF-8 byte length overflow, Windows reserved names, `0o700`, `O_CREAT|O_EXCL|O_NOFOLLOW`, misses `/FileAttachment` annotations.
- `tools/textdiff.py`, `visualdiff.py`, `imgthumb.py`, `crop.py`, `impose.py`, `blankpdf.py`, `annotations.py`, `outline.py`: missing `math.isfinite()`, unbounded diff input, aspect-ratio distortion, missing EXIF transpose & alpha compositing, `impose.py` mm-vs-pt clamp, `annotations.py` `visible_box`/unknown action/orphan `/Popup`, `outline.py` bool/control-char/`/Count`, font duplication bloat.
- `scripts/backup.sh`, `migrate.sh`, `verify-backup.py`, `runtime-sbom.py`: unverified rclone encryption, JSON escaping bug, unchecked `source` of root env files, over-permissive DB grants (`audit_log`/`security_events`/`schema_migrations`), `PGPASSWORD` in env, disabled `EXIT` trap before rclone, tar duplicate/traversal validation, hardcoded Drogon version & missing subprocess timeouts.
- `migrations/001..009`: missing FK/cleanup/query indexes, missing `CHECK` constraints, missing `share_links` brute-force lockout columns.

### Frontend Security, Bugs, Mobile, A11y, SEO & i18n
- `local-pdf.ts` / `local-tool.tsx`: dimension decode bomb, missing `maxPages`, peak memory buffer copies, image MIME fallback.
- `pdf.ts`: missing bundled `cmaps/`, `standard_fonts/`, `wasm/`, unconditional `withCredentials`.
- `EditorPage.tsx`: `confirm_signatures` inside `params` instead of top level, full JSON.stringify dirty check & per-keystroke undo clone, `Stamp` icon instead of `Eye`/`EyeOff`.
- `ToolRunnerPage.tsx`: sticky Run bar overlaps mobile bottom nav, `fill_forms` strips empty strings, stale `confirmSignatures`, unfiltered `accept`, 500-page silent cap, unprefilled metadata, missing color pickers, missing `.catch()`, `RedactionPanel` horizontal overflow on mobile.
- Multiple swallowed errors, unhandled rejections, `localStorage` without `try/catch`, missing `encodeURIComponent`, synchronous `URL.revokeObjectURL`, `crypto.randomUUID()` fallback, `TrashPage` wrong label, `DraftsPage` wrong delete title, `ProtectedRoute` dropping query/hash, `PublicHeader` mobile menu bugs, hardcoded `/help` link, `Switch`/`Dialog`/`Menu`/`Tabs`/`CommandPalette` a11y gaps, raw JSON dumps in UI.
- SEO & PWA: stale checked-in `public/sitemap.xml`, missing `xhtml:link` hreflang in sitemap, `robots.txt` `/s$` misses query strings, wrong Romanian `BreadcrumbList` URLs, missing `SoftwareApplication`/`FAQPage` on landing page, no offline Service Worker / `share_target` / `file_handlers`, `lighthouserc.cjs` checks performance only, dead `public/seo-fallback.js`.
- i18n: key parity is 100% (1,347 EN/RO keys, 37/37 tool SEO pages), but numerous components/pages contain hardcoded English strings bypassing `t()`.

## Remediation Stages

1. Audit report & Python helper security/correctness hardening (`tools/*.py`, `tests/python/`).
2. Backend C++ API, core, and worker hardening (`backend/`).
3. Migrations (`010_hardening_and_indexes.sql`), operational scripts, and NGINX hardening.
4. New backend PDF capabilities (underlay/tiled/image watermarks, Bates numbering, bookmark/size splitting, search-and-redact PII preview, enhanced inspection with links/space breakdown/cryptographic signature details, scan cleanup, JSON/Markdown table export).
5. Frontend security, functional bugs, memory leaks, bundled PDF.js assets, and hardened local tools.
6. Frontend interactive & mobile/responsive features (live landing dropzone, in-browser watermark/page-numbers/PDF-to-images/metadata/page-picker, viewer pro, editor pro, compare slider, inspect pro, auto-redact PII UI, command palette & dashboard upgrades).
7. Complete EN/RO localization (remove hardcoded English strings).
8. SEO, offline Service Worker/PWA, and CI upgrades.
9. Full verification, docs/changelog update, commit audit, and final push.

## Status

Stages 1–8 are implemented and committed on `main`:

- `860c66d` — Harden Python document helpers and fix redaction bypasses
- `57307a1` — Harden backend API, storage, worker and input validation
- `6df36a7` — Harden migration, operational scripts and NGINX limits
- `064081e` — Add smart split, PII bbox search, scan cleanup and share lockout
- `93e6dd2` — Fix frontend editor, viewer, admin, auth and tool bugs
- `096b73d` — Add hero inspector, browser PDF tools, compare slider, inspect details and PII scan UI
- `3b534e3` — Complete EN/RO localization parity and fix RO breadcrumb URLs
- `7e76944` — Add offline service worker, hreflang sitemap, new tool SEO pages and CI checks

### Verification Results

- **Python helpers & scripts:** `python3 -m compileall -q tools tests/python scripts` and `python3 -m unittest discover -s tests/python -v` — **44/44 passed** (33.6s).
- **Backend C++ Release:** `cmake --build build -j4 && ctest --test-dir build --output-on-failure` — `unit` **passed** (1.93s); `job-lifecycle` **skipped** (no isolated PostgreSQL DSN configured).
- **Backend C++ ASan/UBSan:** `cmake --build build-asan -j4 --target docforge-tests && ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir build-asan -R '^unit$' --output-on-failure --timeout 45` — `unit` **passed** (2.58s, zero leaks/UB/ASan findings).
- **Frontend:** `npm run typecheck`, `vitest run` (**31/31 passed**), `vite build` + `generate-seo.mjs` (**88 SEO routes / 80 localized tool pages / 40 catalog entries**), `check:seo` (**passed**), `check:budgets` (`index.js` **182.3 KiB gzip**, `index.css` **12.0 KiB gzip**), `npm audit --omit=dev --audit-level=high` (**0 vulnerabilities**).
- **Operational scripts & NGINX:** `bash -n scripts/backup.sh scripts/migrate.sh scripts/provision-db.sh` (**passed**); `node --check frontend/public/sw.js` (**passed**); `nginx -t` on a rendered temporary copy of `deploy/nginx-ci.conf` (**syntax ok, test successful**, harmless duplicate `mjs` warning on nginx 1.28.3).
- **Residual / unverified items:**
  - Live production deployment (`docforge.micutu.com`) was intentionally not mutated; production still runs `2.0.0` until explicitly deployed with migrations `007–010`, rebuilt binaries, `frontend/dist`, and updated NGINX configs.
  - Database-backed integration tests (`job-lifecycle`, migration `001–010` execution) and Playwright E2E/mobile browser suites were not run against an isolated PostgreSQL instance in this session.
  - `deploy/nginx-docforge.conf` is a server-block snippet requiring the host `http {}` zones and was reviewed statically rather than reloaded on live NGINX.
  - `defusedxml` is not installed on the VPS (helpers enforce bounded entity-free XML parsing with stdlib `xml.etree.ElementTree`).
