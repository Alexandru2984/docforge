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
| A-01 | Medium | `routes_auth.cc` `/auth/totp/verify`, login | TOTP codes can be replayed inside their ±1 step window; no last-used step is recorded (RFC 6238 §5.2). | Open |
| A-02 | Medium | `routes_auth.cc:226` | Second-factor brute force: an MFA-pending session is limited only per client IP (15/15 min). A distributed attacker who knows the password can keep guessing against the same pending session. No per-user or per-session failure cap. | Open |
| A-03 | Medium | `auth.cc:161`, `routes_auth.cc:226` | MFA-pending sessions live 14 days and the session token is not rotated when the second factor completes. | Open |
| A-04 | Medium | `routes_auth.cc:464-515` | Enabling 2FA requires no re-authentication. A stolen session can bind the attacker's authenticator and lock the owner out (password reset does not clear 2FA). Disabling 2FA requires only the password, not a second factor. | Open |
| A-05 | Medium | `routes_auth.cc:372,517,698` | Password re-verification on change-password, 2FA disable and account deletion is not rate limited: a stolen session is a password-guessing oracle, and each guess costs 64 MiB of Argon2 memory on the API. | Open |
| A-06 | Medium | 2FA | No recovery codes: a lost authenticator means a permanently locked account unless an administrator intervenes in the database. | Open |
| A-07 | Low | `routes_auth.cc` reset-password | Password reset (account recovery) keeps existing API tokens, so an attacker's token survives recovery. | Open |
| A-08 | Low | `auth.cc` `authenticate` | `sessions.last_seen_at` is never updated; the sessions page shows creation time as "last seen". | Open |
| A-09 | Low | `helpers.cc:161` | Audit log rows always store IP `127.0.0.1`, so administrative forensics have no client address. | Open |
| A-10 | Medium | `routes_docs.cc:101`, `routes_jobs.cc:336` | Bulk download and job ZIP bundles are built synchronously on an API I/O thread with no total-size cap (100 × 100 MiB) and no per-user rate limit; repeated requests fill the temp volume for two hours. | Open |
| A-11 | Low | `state.h:37` | The in-memory rate limiter evicts only buckets idle for one hour once 20 000 keys exist; keys derived from attacker-chosen emails grow memory without a hard bound. | Open |
| A-12 | Low | `auth.cc:600,630` | Base32 encode/decode shift a signed `int` accumulator without masking: signed overflow is undefined behavior on every TOTP secret. | Open |
| A-13 | Low | `documents.cc:540` | Library search passes `%`/`_` through to `ILIKE`; searching `50%` matches unrelated names. | Open |
| A-14 | Low | `routes_docs.cc:896`, restore/purge/admin user routes | Folder rename to an existing name and non-UUID path ids produce HTTP 500 instead of 409/404. | Open |
| A-15 | Low | `AuthPages.tsx:128` | `safeNext` accepts `/\host` and control characters; React Router resolves backslash paths against the origin. Not exploitable today because login uses `replace`, but fragile. | Open |
| A-16 | Low | NGINX snippet | No `Cross-Origin-Opener-Policy`/`Cross-Origin-Resource-Policy`; HSTS lacks `preload` eligibility review. | Open |
| A-17 | Low | `frontend/package.json` | Dev-only advisories: Vitest 3 (`@vitest/mocker` path traversal, `tinypool` prototype pollution). Not shipped to browsers. | Open |
| A-18 | Info | `/api/v1/capabilities` | Discloses installed tool inventory to anonymous clients. Accepted: the public tool pages use it to mark disabled features. | Accepted |

### Notes on accepted design decisions

- The rate limiter remains per process (documented in `docs/security.md`).
- Administrators can generate reset links for any user, including other
  administrators; administrators are trusted principals by design.
- Thumbnails are cached privately for one hour in the browser.

## Product, UX and SEO findings

| ID | Area | Finding | Status |
| --- | --- | --- | --- |
| P-01 | Mobile | `/app/settings` overflows horizontally at 390 px (page width 744 px). | Open |
| P-02 | Mobile | Dashboard/admin stat cards and library cards render one per row; the library sidebar and storage card push documents below the fold. | Open |
| P-03 | Mobile | No bottom navigation; the `Ctrl K` hint is shown on touch devices. | Open |
| P-04 | i18n | The English landing hero mockup shows Romanian strings. | Open |
| P-05 | Growth | Public visitors cannot try any tool without an invitation-only account. | Open |
| P-06 | Collaboration | No way to hand a processed file to someone else. | Open |
| P-07 | Engagement | No onboarding, no job-completion notification when the tab is in the background, no shortcut help, no quota warning. | Open |
| P-08 | Privacy | No self-service export of account data. | Open |
| P-09 | SEO | `og:image` is SVG (ignored by most social networks); no web manifest, touch icon or `SoftwareApplication`/`FAQPage` structured data. | Open |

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
