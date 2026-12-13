# Deployment

Production URL: **https://docforge.micutu.com**

This document describes the actual deployment on the shared VPS. Do not run
destructive steps against shared infrastructure without authorization.

## Host layout

| Path | Purpose | Owner/mode |
| --- | --- | --- |
| `/home/micu/docforge` | source repository | `micu` |
| `/opt/docforge/bin` | `docforge-api`, `docforge-worker` | root, 0755 |
| `/opt/docforge/helpers` | Python adapters | root, 0755 |
| `/opt/docforge/share/docforge` | OpenAPI + migration asset | root, 0755 |
| `/var/lib/docforge` | private storage root | `docforge:docforge` 0750 |
| `/var/lib/docforge/objects` | sharded documents | 0750 |
| `/var/lib/docforge/thumbs` | thumbnails | 0750 |
| `/var/lib/docforge/tmp` | upload/job working data | 0700 |
| `/etc/docforge/docforge.env` | runtime config and secrets | root:docforge 0640 |
| `/etc/docforge/migrate.env` | migration password | root:root 0600 |
| `/etc/docforge/initial-admin.txt` | initial admin password | root:root 0600 |
| `/var/www/docforge` | built SPA | root, 0755/0644 |
| `/var/backups/docforge` | project-scoped backups | root, 0700/0750 |

The service account `docforge` is a system user with `/usr/sbin/nologin` and home
`/var/lib/docforge`. The application never runs as root.

## Processes

### `docforge-api.service`

- `/opt/docforge/bin/docforge-api`
- loopback listener `127.0.0.1:18100`
- 4 Drogon I/O threads, 8 DB connections
- `Restart=always`, memory limit 1 GiB, CPU quota 200%
- `ProtectSystem=strict`, `ProtectHome`, `NoNewPrivileges`, private tmp,
  restricted address families, `ReadWritePaths=/var/lib/docforge`

### `docforge-worker.service`

- `/opt/docforge/bin/docforge-worker`
- 2 worker threads, 3 DB connections
- `PrivateNetwork=true`; database reached through the PostgreSQL Unix socket
- memory limit 3 GiB, CPU quota 250%
- per-job subprocess limits: 3 GiB virtual address space, 1 GiB file size, 512 fds,
  300 s default timeout

Enable/start:

```bash
sudo systemctl daemon-reload
sudo systemctl enable --now docforge-api.service docforge-worker.service
sudo systemctl enable --now docforge-backup.timer
```

The backup timer runs a daily project-scoped backup at 03:30 with a randomized
delay; see `docs/operations.md`.

Logs:

```bash
sudo journalctl -u docforge-api -f
sudo journalctl -u docforge-worker -f
```

## Database

- Database: `docforge`
- Owner/migration role: `docforge_owner` (password in root-only `migrate.env`)
- Runtime role: `docforge` (peer authentication over the local Unix socket,
  DML privileges only, no superuser/createdb/createrole)
- Cluster: existing PostgreSQL 18 instance; no global restart or reconfiguration

Provision and migrate:

```bash
sudo scripts/provision-db.sh
sudo scripts/migrate.sh
```

Provisioning is idempotent. Migrations are applied in version order and recorded
in `schema_migrations`. Runtime privileges are re-granted after migrations.

Verify permissions:

```bash
sudo -u docforge psql -d docforge -c 'select current_user, count(*) from documents'
```

## Build and release

Build in a fresh directory or an isolated build runner. Run the tests and
verify the exact Git revision before activating staged artifacts. Use a
bounded build on a shared server.

```bash
cmake -S . -B /path/to/staging/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build /path/to/staging/build -j2
ctest --test-dir /path/to/staging/build --output-on-failure
cmake --install /path/to/staging/build --prefix /path/to/staging/backend
(cd frontend && npm ci && npm run build && npm run check:seo && npm run check:budgets)
```

Generate and verify a local DocForge backup before activation. Preserve the
previous binaries, helpers and web root as rollback artifacts. Activate the
staged directories on the same filesystem with atomic exchanges. Copy legacy
hashed assets into the staged web root so existing browser tabs can load their
lazy chunks during rollout. Install the backup script and verifier under
`/opt/docforge/libexec` as root-owned files before activating the backup unit.

Validate DocForge's NGINX changes with `nginx -t` and reload when the
configuration changes. Restart only the DocForge API and worker. Verify the
public route, the service health and the application version before calling the
deployment complete.

The 2.0.0 activation retained the 1.7.1 directories for rollback. Both releases
use schema 001–006.

The 2.1.0 release adds migrations 007 (two-factor replay protection and
re-authentication), 008 (recovery codes) and 009 (share links). They only add
tables and columns, so the 2.0.0 binaries keep working on the migrated schema
and a binary rollback does not require a schema rollback. Apply them with
`sudo scripts/migrate.sh` before activating the new API and worker. The release
also changes all three NGINX files listed below (share page location, web app
manifest MIME type, `noindex` for `/s`, cross-origin opener/resource policies);
install them together and run `nginx -t` before the reload. The
[release-readiness report](release-readiness.md#production-activation-and-rollback)
records the deployed revision, browser checks and rollback command.

## Environment

`/etc/docforge/docforge.env` is loaded by both services. Required secrets:

- `DOCFORGE_SESSION_SECRET` (≥32 random characters)
- `DOCFORGE_ENCRYPTION_KEY` (base64-encoded 32 bytes)
- PostgreSQL runtime user/host; password only if TCP auth is used

Optional:

- `DOCFORGE_RESEND_API_KEY` and `DOCFORGE_MAIL_FROM` for transactional email.

Generate secrets with:

```bash
openssl rand -base64 48   # session secret
openssl rand -base64 32   # encryption key
```

Do not print secret values into tickets, logs or chat. The initial admin password
was written to `/etc/docforge/initial-admin.txt` (0600) and the bootstrap variables
were removed from the environment after the account was created. Delete that file
after transferring the password to a password manager.

## NGINX

Files:

- `/etc/nginx/sites-available/docforge.micutu.com`
  (symlinked from `sites-enabled/`)
- `/etc/nginx/snippets/docforge-security.conf`
- `/etc/nginx/conf.d/docforge-limits.conf`

Project config:

- serves `/var/www/docforge` with SPA fallback
- proxies `/api/` and `/health` to `127.0.0.1:18100`
- separates auth rate limiting from general API traffic
- request body limit 260 MiB, API read/send timeout 300 s
- no direct access to `/var/lib/docforge`
- security headers and private no-store/noindex headers
- reuses the pre-existing Cloudflare real-IP and origin-guard includes
- rejects non-Cloudflare direct origin requests (`$from_cloudflare_origin`)
- serves `/s` (share download page) as a static page with `noindex`
- sends `Cross-Origin-Opener-Policy: same-origin` everywhere and
  `Cross-Origin-Resource-Policy: same-origin`, except `cross-origin` for social
  preview images and icons so other sites can embed link previews

Validate and reload only after a successful test:

```bash
sudo nginx -t
sudo systemctl reload nginx
```

Rollback: restore the previous vhost/snippet/limits files and run `nginx -t`
followed by a reload. The DocForge vhost is isolated by `server_name`.

## TLS

Certificate issued with the existing Certbot account:

```bash
sudo certbot certonly --webroot -w /var/www/letsencrypt \
  -d docforge.micutu.com --non-interactive --agree-tos \
  --cert-name docforge.micutu.com \
  --account 144beb7aaea99c05cede7cc247836afa
```

Files live in `/etc/letsencrypt/live/docforge.micutu.com/`. Existing automatic
renewal handles renewal. Verify with:

```bash
sudo certbot certificates --cert-name docforge.micutu.com
```

Do not disable certificate verification or expose the origin to bypass
Cloudflare.

## Cloudflare Tunnel

No tunnel or DNS change was required. The existing locally managed
`cloudflared.service` uses `/etc/cloudflared/config.yml` with a catch-all ingress
to `https://127.0.0.1:443`; `docforge.micutu.com` already resolves through
Cloudflare and is routed to NGINX by hostname. No unrelated routes were modified.

## AppArmor

The distribution ships enforcing profiles for `/usr/bin/qpdf` and `/usr/bin/gs`
that deny reads outside user home/temp paths. Project-scoped local rules were added:

- `/etc/apparmor.d/local/qpdf`
- `/etc/apparmor.d/local/gs`

Each contains `owner /var/lib/docforge/** rw,` and was loaded with
`apparmor_parser -r` for that profile only. No other AppArmor profile was
modified. LibreOffice's stock profile is in complain mode.

## Post-deployment verification

```bash
dig +short docforge.micutu.com
curl -fsS https://docforge.micutu.com/health
curl -fsS https://docforge.micutu.com/api/v1/capabilities | jq
curl -fsS -D- -o /dev/null https://docforge.micutu.com/ | grep -i 'content-security-policy'
```

Functional smoke tests (synthetic data only):

```bash
cd frontend
DOCFORGE_E2E_EMAIL=... DOCFORGE_E2E_PASSWORD=... npx playwright test
```

The suite covers public/mobile pages, login, upload, analysis, PDF viewer,
compression, editor export, UI-driven redaction and cleanup. Do not run load tests
against production.

## Rollback

1. Restore the prior DocForge binary, helper and web directories by exchanging
   them with the retained release.
2. If the DocForge vhost changed, restore its saved configuration, run
   `nginx -t` and reload NGINX. Validate and reload systemd unit definitions when
   restoring an applicable unit.
3. Restart the DocForge API and worker and recheck health and the public site.
4. Keep additive migration 006 when returning to 1.7.0. Its table preserves
   any unresolved file manifests until a release with reconciliation returns.
   Validate any data restore in isolation before considering a separately
   authorized production recovery.

## Email status

Resend is implemented but **not configured** on this deployment because no
authorized DocForge-specific API key was provided. Invitations and password-reset
links are generated by the admin UI and must be shared manually. Registration is
set to invitation-only. To enable email:

1. obtain a Resend API key authorized for the sender domain;
2. add `DOCFORGE_RESEND_API_KEY` to `/etc/docforge/docforge.env` (0600/0640);
3. restart both services;
4. verify the admin email status panel and send an invitation to a synthetic test
   address.

Never reuse or extract credentials from another application's configuration.

## Production impact record

Created outside the repository:

- system user `docforge`
- `/opt/docforge`, `/var/lib/docforge`, `/var/www/docforge`, `/etc/docforge`,
  `/var/backups/docforge`
- database `docforge`, roles `docforge_owner` and `docforge`
- systemd units `docforge-api.service`, `docforge-worker.service`,
  `docforge-backup.service` and `docforge-backup.timer`
- optional `/etc/docforge/backup.env` for encrypted rclone offsite backup
- project-scoped veraPDF CLI at `/opt/docforge/verapdf` for PDF/A validation
- LibreOffice Writer/Calc for local DOCX reconstruction
- NGINX vhost, security snippet and rate-limit zone
- Let's Encrypt certificate for `docforge.micutu.com`
- AppArmor local qpdf/gs rules

Installed system packages (Ubuntu packages, no global upgrade):

`ninja-build qpdf poppler-utils libargon2-dev img2pdf ocrmypdf python3-pikepdf
python3-reportlab python3-pil imagemagick libmagic-dev libreoffice-writer
libreoffice-calc libreoffice-impress`

Shared services: NGINX configuration was validated and reloaded (not restarted);
PostgreSQL was not restarted; Cloudflare Tunnel and DNS were not modified; Docker
was not touched. Other applications were not intentionally modified. The
deployment cannot prove absolute absence of unrelated background activity on a
shared host, but no commands were run against other projects.
