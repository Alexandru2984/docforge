# Operations, retention and recovery

## Health and observability

- `GET /health` — database, storage and process check; exposed through NGINX at
  `/health`.
- `GET /ready` — database, storage and helper availability; loopback only.
- `systemctl status docforge-api docforge-worker`
- `journalctl -u docforge-api -u docforge-worker`
- `systemd-cgtop` or `systemctl show -p MemoryCurrent -p MemoryPeak` for
  per-service memory.
- Administration → Overview shows users, documents, storage, queue status, email
  outbox and feature flags.

Structured API errors include a request identifier (`X-Request-ID`). Worker logs
include job IDs and tool exit codes, but not document contents, passwords or
tokens. Do not enable verbose request-body logging in production.

## Retention

Runtime settings (Administration → Limits & features):

| Setting | Default |
| --- | --- |
| Temporary upload TTL | 24 h |
| Temporary output TTL | 168 h (7 days) |
| Job expiry | 30 days |
| Email outbox purge | 7 days |
| Sessions purge | revoked/expired older than 30 days |
| Security events | 180 days |
| Audit log | 365 days |

The API maintenance timer runs every 5 minutes for expired documents/jobs and
stale workers, every hour for long-retention cleanup, and every minute for the
email outbox. Cleanup is bounded (100–200 rows per pass). Orphaned bundle ZIPs are
removed after two hours.

User deletion removes live document files and rows before deleting the account.
Backups may retain copies according to their own retention.

## Backup

Run as root:

```bash
sudo scripts/backup.sh
```

Default output: `/var/backups/docforge/<UTC timestamp>/` containing:

- `database.dump` — PostgreSQL custom-format dump via owner role
- `storage.tar` — objects and thumbnails (temporary work excluded)
- `config.tar` — DocForge env files and project-specific service/NGINX config
- `sha256sums` — checksums verified before publication
- `manifest.json` — document count, storage/database sizes and timestamps

Backups are built in `.partial-<stamp>` and renamed to the timestamped directory
only after archive validation and checksum verification. The script compares a
document-count/storage-key summary before and after the dump and retries a
bounded number of times when documents change during the copy.

A project-scoped systemd timer is installed:

- `docforge-backup.timer` runs daily at 03:30 with a randomized delay.
- `docforge-backup.service` executes `scripts/backup.sh` as root with idle I/O
  priority.
- Retention defaults to 14 days; adjust `RETENTION_DAYS` in the script
  environment if needed.

The script checks available disk space before writing (two complete copies plus
a safety margin), uses a non-blocking lock to prevent concurrent runs, and writes
the latest status to `/var/lib/docforge/backup-status.json` (root:docforge 0640).
The administration overview reads this status.

Optional encrypted offsite backup uses the existing rclone configuration:

```bash
# /etc/docforge/backup.env
RCLONE_CONFIG=/home/micu/.config/rclone/rclone.conf
BACKUP_RCLONE_REMOTE=gdrive-vps-crypt:docforge
BACKUP_RCLONE_RETENTION_DAYS=7
```

Only timestamped folders under the DocForge-scoped remote prefix are pruned.
The remote is an encrypted rclone crypt remote; the configuration is read from
the interactive account and is not copied into the repository. If offsite upload
or verification fails, the local backup remains valid and the status becomes
`local_only` (the service exits non-zero for visibility).

`BACKUP_ROOT`, `RETENTION_DAYS`, `STATUS_FILE`, `BACKUP_RCLONE_REMOTE`,
`BACKUP_RCLONE_RETENTION_DAYS` and the config paths can be overridden through the
environment.

The systemd backup entry point and verifier are installed in the root-owned
`/opt/docforge/libexec` directory. Before publication the verifier matches
document paths, sizes and SHA-256 digests in the dump against the storage
archive. The `--local-copy` mode skips offsite writes and retention processing
for a separately scoped release backup.

An archive taken during output preparation can contain staged files and an
active publication manifest. Those files become visible as documents only
after publication commits. An isolated 2.0 restore verified that maintenance
requeues a stale restored attempt and reconciles its manifest after confirming
there are no published references.

## Restore verification (isolated)

Never test restores against production data. On a disposable database:

```bash
sudo -u postgres createdb -O docforge_owner docforge_restore_test
sudo PGPASSWORD="$(sudo awk -F= '/MIGRATE_DB_PASSWORD/{print $2}' /etc/docforge/migrate.env)" \
  pg_restore -h 127.0.0.1 -U docforge_owner -d docforge_restore_test \
  /var/backups/docforge/<stamp>/database.dump
sudo -u postgres psql -d docforge_restore_test -c 'select count(*) from users'
sudo -u postgres dropdb docforge_restore_test
```

Restore storage into a new empty directory and compare checksums; do not overwrite
the live store during verification.

## Full restore

1. Stop `docforge-api` and `docforge-worker`.
2. Restore the matching database dump into `docforge` using `pg_restore --clean
   --if-exists` only after taking a current backup and verifying authorization.
3. Restore `storage.tar` into `/var/lib/docforge` while preserving ownership
   (`docforge:docforge`) and modes (0750/0640).
4. Restore `/etc/docforge/` and the project systemd/NGINX files from `config.tar`.
5. Validate configuration and start services.
6. Smoke-test login, upload, analysis, one processing job and one download.
7. If the restore was destructive, remove the temporary safety backup only after
   verification.

## Upgrade procedure

1. Read the diff and run the test suite.
2. Back up the database and storage.
3. Build and install binaries/helpers/static assets.
4. Apply migrations as the owner role.
5. Restart only DocForge services.
6. Verify `/health`, login, upload, viewer, one PDF operation and cleanup.
7. Keep the previous binaries and static directory for rollback.

Do not perform distribution upgrades, global package upgrades, Docker prunes,
PostgreSQL restarts or Cloudflare tunnel changes as part of a DocForge upgrade.

## Incident playbook

### Worker stuck or not claiming jobs

- `systemctl status docforge-worker`
- check `journalctl -u docforge-worker`
- inspect `select status, count(*) from jobs group by status;`
- stale running jobs are requeued after twice the job timeout; restarting the
  worker triggers recovery immediately.
- Abandoned output files with publication manifests are reconciled during
  API maintenance. If PostgreSQL is unavailable, the files are retained.
  Leave the manifests and their files together while investigating.

### Queue backlog

- Check worker memory/CPU and recent failed jobs.
- Do not raise concurrency without checking available RAM (LibreOffice and OCR are
  the heaviest processes).
- Cancel problematic jobs through Administration → Jobs.
- Temporary outputs and expired jobs are cleaned automatically.

### OCR or conversion failures

- OCR: confirm the language pack exists (`tesseract --list-langs`) and the request
  is within page limits; encrypted PDFs must be unlocked first.
- Office: confirm `soffice` exists and the worker profile can be created; check for
  unsupported macros/external links.
- qpdf/gs: verify the PDF is not damaged and check AppArmor denials in `dmesg`.

### Database unavailable

- API returns 503; the service retries on the next request.
- Do not restart PostgreSQL globally without authorization.
- Use the dedicated runtime role for diagnostics; migrations need the owner role.

### Suspected secret exposure

- Rotate the specific credential: session secret (invalidates all sessions),
  encryption key (TOTP/job secrets become unreadable; reset TOTP and re-encrypt
  active job secrets), database password, or Resend key.
- Never print the old value.
- Review `security_events` and `audit_log`; preserve logs before cleanup.

### Disk pressure

- Check `/var/lib/docforge` usage and per-user quotas.
- Remove only expired DocForge files or run the bounded cleanup logic.
- Do not delete unrelated application data or run broad system cleanup.

## Log retention

Journald retains logs according to host policy. Do not add a separate logging
stack solely for DocForge. Restrict journal access to administrators. Logs must
never contain document contents, extracted text, passwords or tokens.
