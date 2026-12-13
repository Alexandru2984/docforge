# Security and product audit — 2026-12-13

- **Scope:** full repository (`backend/`, `frontend/`, `tools/`, `migrations/`,
  `deploy/`, CI) and the live deployment configuration on the shared VPS
  (NGINX vhost, snippets, systemd units, Cloudflare Tunnel ingress), inspected
  read-only.
- **Revision audited:** `e112833` (`main`, DocForge 2.0.0).
- **Method:** manual review of every authentication, session, CSRF, upload,
  download, storage and subprocess path; diff of live NGINX/systemd files
  against `deploy/`; dependency audit (`npm audit`); browser inspection of the
  public site and of an isolated local instance (private PostgreSQL 18 cluster,
  API/worker on non-production ports) at 1366 px and 390 px widths.
- **Baseline checks:** backend unit tests, frontend typecheck and Vitest,
  Python helper tests — all passing before changes.
- **Limitations:** no live exploitation against production; findings were
  reproduced locally or confirmed by reading the code. The PostgreSQL
  job-lifecycle suite was not run locally (it requires `DOCFORGE_TEST_DATABASE`).

The codebase is already well hardened (Argon2id, hashed session/API tokens,
per-session CSRF synchronizer tokens, owner-scoped SQL everywhere, fixed-argv
subprocesses with rlimits, `PrivateNetwork` worker, strict CSP). The findings
below are what remained.

## Live deployment

| Check | Result |
| --- | --- |
| `/etc/nginx/sites-available/docforge.micutu.com` vs `deploy/nginx-docforge.conf` | identical |
| Security snippet and limits vs `deploy/` | identical |
| systemd units vs `deploy/` | identical |
| API listener | `127.0.0.1:18100` only |
| Cloudflare real-IP + origin guard | in place (`conf.d/cloudflare-realip.conf`, `cloudflare-origin-guard.conf`) |
| Services | `docforge-api`, `docforge-worker` active |

## Findings

Severity: **High** = realistic account or data compromise; **Medium** =
exploitable with preconditions or meaningful abuse; **Low** = defense in depth,
correctness or information quality.

| ID | Severity | Component | Finding | Status |
| --- | --- | --- | --- | --- |
| A-01 | Medium | `routes_auth.cc` `/auth/totp/verify`, login | TOTP codes can be replayed inside their ±1 step window; no last-used step is recorded (RFC 6238 §5.2). | Fixed (`ea3bd50`) |
| A-02 | Medium | `routes_auth.cc:226` | Second-factor brute force: an MFA-pending session is limited only per client IP (15/15 min). A distributed attacker who knows the password can keep guessing against the same pending session. No per-user or per-session failure cap. | Fixed (`ea3bd50`) |
| A-03 | Medium | `auth.cc:161`, `routes_auth.cc:226` | MFA-pending sessions live 14 days and the session token is not rotated when the second factor completes. | Fixed (`ea3bd50`) |
| A-04 | Medium | `routes_auth.cc:464-515` | Enabling 2FA requires no re-authentication. A stolen session can bind the attacker's authenticator and lock the owner out (password reset does not clear 2FA). Disabling 2FA requires only the password, not a second factor. | Fixed (`ea3bd50`, `f6f8de2`) |
| A-05 | Medium | `routes_auth.cc:372,517,698` | Password re-verification on change-password, 2FA disable and account deletion is not rate limited: a stolen session is a password-guessing oracle, and each guess costs 64 MiB of Argon2 memory on the API. | Fixed (`ea3bd50`) |
| A-06 | Medium | 2FA | No recovery codes: a lost authenticator means a permanently locked account unless an administrator intervenes in the database. | Fixed (`f6f8de2`) |
| A-07 | Low | `routes_auth.cc` reset-password | Password reset (account recovery) keeps existing API tokens, so an attacker's token survives recovery. | Fixed (`ea3bd50`) |
| A-08 | Low | `auth.cc` `authenticate` | `sessions.last_seen_at` is never updated; the sessions page shows creation time as "last seen". | Fixed (`ea3bd50`) |
| A-09 | Low | `helpers.cc:161` | Audit log rows always store IP `127.0.0.1`, so administrative forensics have no client address. | Fixed (`ea3bd50`) |
| A-10 | Medium | `routes_docs.cc:101`, `routes_jobs.cc:336` | Bulk download and job ZIP bundles are built synchronously on an API I/O thread with no total-size cap (100 × 100 MiB) and no per-user rate limit; repeated requests fill the temp volume for two hours. | Fixed (`1b6b584`) |
| A-11 | Low | `state.h:37` | The in-memory rate limiter evicts only buckets idle for one hour once 20 000 keys exist; keys derived from attacker-chosen emails grow memory without a hard bound. | Fixed (`1b6b584`) |
| A-12 | Low | `auth.cc:600,630` | Base32 encode/decode shift a signed `int` accumulator without masking: signed overflow is undefined behavior on every TOTP secret. | Fixed (`ea3bd50`) |
| A-13 | Low | `documents.cc:540` | Library search passes `%`/`_` through to `ILIKE`; searching `50%` matches unrelated names. | Fixed (`1b6b584`) |
| A-14 | Low | `routes_docs.cc:896`, restore/purge/admin user routes | Folder rename to an existing name and non-UUID path ids produce HTTP 500 instead of 409/404. | Fixed (`1b6b584`) |
| A-15 | Low | `AuthPages.tsx:128` | `safeNext` accepts `/\host` and control characters; React Router resolves backslash paths against the origin. Not exploitable today because login uses `replace`, but fragile. | Fixed (`ea3bd50`) |
| A-16 | Low | NGINX snippet | No `Cross-Origin-Opener-Policy`/`Cross-Origin-Resource-Policy`; HSTS lacks `preload` eligibility review. | Partly fixed (`824c13b`): COOP/CORP added; HSTS preload not submitted |
| A-17 | Low | `frontend/package.json` | Dev-only advisories: Vitest 3 (`@vitest/mocker` path traversal, `tinypool` prototype pollution). Not shipped to browsers. | Fixed (`c80384d`) |
| A-18 | Info | `/api/v1/capabilities` | Discloses installed tool inventory to anonymous clients. Accepted: the public tool pages use it to mark disabled features. | Accepted |

### Notes on accepted design decisions

- The rate limiter remains per process (documented in `docs/security.md`).
- Administrators can generate reset links for any user, including other
  administrators; administrators are trusted principals by design.
- Thumbnails are cached privately for one hour in the browser.

## Product, UX and SEO findings

| ID | Area | Finding | Status |
| --- | --- | --- | --- |
| P-01 | Mobile | `/app/settings` overflows horizontally at 390 px (page width 744 px). | Fixed (`17e76db`) |
| P-02 | Mobile | Dashboard/admin stat cards and library cards render one per row; the library sidebar and storage card push documents below the fold. | Fixed (`17e76db`) |
| P-03 | Mobile | No bottom navigation; the `Ctrl K` hint is shown on touch devices. | Fixed (`17e76db`) |
| P-04 | i18n | The English landing hero mockup shows Romanian strings. | Fixed (`17e76db`) |
| P-05 | Growth | Public visitors cannot try any tool without an invitation-only account. | Fixed (`0196d21`) |
| P-06 | Collaboration | No way to hand a processed file to someone else. | Fixed (`b47ea05`) |
| P-07 | Engagement | No onboarding, no job-completion notification when the tab is in the background, no shortcut help, no quota warning. | Fixed (`85aaa5c`) |
| P-08 | Privacy | No self-service export of account data. | Fixed (`85aaa5c`) |
| P-09 | SEO | `og:image` is SVG (ignored by most social networks); no web manifest or touch icon. (The original finding also listed missing `SoftwareApplication`/`FAQPage` structured data; that was wrong: tool pages already emit both.) | Fixed (`824c13b`); structured data already existed |

## Remediation plan

1. Audit report (this document).
2. Authentication hardening: A-01…A-05, A-07…A-09, A-12, with migration 007
   and unit tests.
3. 2FA recovery codes (A-06).
4. API robustness: A-10, A-11, A-13, A-14.
5. Frontend hardening and responsive redesign: A-15, P-01…P-04.
6. In-browser tools for public visitors (P-05).
7. Share links (P-06), feature-flagged and owner-scoped.
8. Engagement and privacy features (P-07, P-08).
9. SEO and installability (P-09), headers (A-16).
10. CI and dependency updates (A-17), documentation.

Each step is verified with the existing unit, Python and browser suites plus
new regression tests, and committed separately. The final section of this
report is updated with verification evidence when the work is complete.

## Remediation results

Work was done on `main` in the commits below (revision range
`4e3286a..f8f68f1`). Production was **not** redeployed as part of this work;
see [Deployment impact](#deployment-impact).

| Step | Commit | Findings |
| --- | --- | --- |
| 2 | `ea3bd50` Harden second-factor and re-authentication flows | A-01…A-05, A-07…A-09, A-12, A-15 |
| 3 | `f6f8de2` Add 2FA recovery codes and QR setup | A-04 (disable needs a code), A-06 |
| 4 | `1b6b584` Bound ZIP bundles, rate limiter memory and invalid input handling | A-10, A-11, A-13, A-14 |
| 5 | `17e76db` Improve the mobile workspace layout | P-01…P-04 |
| 6 | `0196d21` Add in-browser PDF tools to public tool pages | P-05 |
| — | `81d4520` Keep the session when a confirmation password is wrong | regression found during step 7 (pre-existing: any 401 signed the user out) |
| 7 | `b47ea05` Add expiring, revocable share links for documents | P-06 |
| 8 | `85aaa5c` Add onboarding, job notifications, shortcuts and data export | P-07, P-08 |
| 9 | `824c13b` Add PNG social previews, web app manifest and isolation headers | P-09, A-16 (partial) |
| 10 | `8f7d500`, `c80384d`, `e4ea848`, `f8f68f1` | editor toolbar reflow, A-17, CI parity, missing Romanian strings |

### Fix details

- **A-01** The last accepted TOTP step is stored per user (`users.totp_last_step`);
  a code for that step or an earlier one is rejected.
- **A-02** Second-factor failures are capped per pending session (5, then the
  session is revoked with `mfa_locked`) and per account (10 per 15 minutes),
  in addition to the per-IP limit (15 per 15 minutes).
- **A-03** MFA-pending sessions expire after ten minutes; when the second
  factor succeeds the pending session is revoked and a new session (new token
  and CSRF secret) is issued.
- **A-04** Starting 2FA setup requires the account password; disabling 2FA
  requires the password and a current code or a recovery code.
- **A-05** Password re-verification is limited to 10 attempts per 15 minutes
  per account before Argon2 runs; failures are recorded as `reauth_failed`
  security events.
- **A-06** Ten single-use recovery codes, stored as keyed hashes, accepted at
  sign-in and for 2FA changes, regenerable from the security page.
- **A-07** A completed password reset revokes all API tokens.
- **A-08** `sessions.last_seen_at` is updated at most once every five minutes
  per session.
- **A-09** The audit log records the request's client address (`client_ip()`,
  i.e. the Cloudflare real IP restored by NGINX) instead of a constant.
- **A-10** ZIP bundles: 1 GB total cap, 30 per hour per account, 30-minute
  expiry; `bundle_too_large` is returned before any file is read.
- **A-11** Per-key windows, LRU eviction above a hard key bound, amortized sweeps.
- **A-12** Base32 uses an unsigned accumulator with masking; unit tests cover
  round trips, invalid input and the RFC 6238 test secret.
- **A-13** `%`, `_` and `\` are escaped for `ILIKE ... ESCAPE`.
- **A-14** Malformed ids return 404, rejected values 400, duplicate folder
  names 409.
- **A-15** `safeNext` accepts only single-slash same-origin paths without
  backslashes or control characters (unit tested).
- **A-16** `Cross-Origin-Opener-Policy: same-origin` everywhere and
  `Cross-Origin-Resource-Policy: same-origin`, relaxed to `cross-origin` only
  for social preview images and icons. HSTS preload submission was not done:
  it is a domain-wide, hard-to-reverse decision for `micutu.com` that belongs
  to the domain owner.
- **A-17** Vitest 5.1.2; `npm audit` (including development dependencies)
  reports 0 vulnerabilities.

### Verification

All results below were measured on 2026-12-13 against the isolated local
instance (private PostgreSQL 18 cluster, API/worker on non-production ports)
unless stated otherwise.

| Check | Result |
| --- | --- |
| Backend `ctest` | 100 % passed (unit and PostgreSQL job-lifecycle suites; the latter against a separate, freshly migrated 001–009 test database) |
| Python helper tests | 31 passed |
| Frontend `tsc`, Vitest | passed; 28 Vitest tests (post-login redirect guard, user agent labels, in-browser PDF operations, translation parity) |
| `npm run build`, `check:seo` (82 URLs), `check:budgets` | passed; initial JS 170.8 KiB gzip, pdf-lib (177 KiB) and PDF.js chunks lazy only |
| `npm audit` (all dependencies) | 0 vulnerabilities |
| Scripted API checks (2FA, re-auth, recovery codes, robustness, share links: 42 checks, data export) | all passed |
| Playwright, full suite against the CI NGINX configuration (`deploy/nginx-ci.conf`) serving the built app | 31 passed after the editor toolbar fix (one geometry test failed consistently before it, also on the pre-audit revision) |
| Horizontal overflow probe at 360 px on every app page | none (settings was 745 px, security 713 px before) |
| In-browser tools | outputs pass `qpdf --check`; page order/rotation verified with pikepdf; removed-page content absent; zero non-GET requests while processing |
| NGINX (temporary prefix, loopback only) | `nginx -t` passed; headers, `noindex` on `/s`, manifest MIME type and CSP compatibility of the in-browser tools verified |

### Deployment impact

The live site still runs 2.0.0. Activating this work requires, in order:
`scripts/migrate.sh` (migrations 007–009, additive only), the rebuilt API and
worker, the rebuilt `frontend/dist`, and the three NGINX files from `deploy/`
(`nginx -t`, then reload). See [deployment](../deployment.md).

### Residual risks

- HSTS preload not submitted (A-16).
- A-18 remains accepted.
- Share links are bearer links: anyone holding the URL can download until the
  link expires, is exhausted or is revoked. Passwords and download limits are
  optional and chosen by the owner.
- In-memory rate limits reset on API restart and are per process.

