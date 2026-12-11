#!/usr/bin/env bash
# Project-scoped DocForge backup: database, private storage, configuration.
# Does not touch other applications. Run as root.
#
# Consistency strategy: storage is archived first, then PostgreSQL is dumped.
# A document summary is compared before and after; if documents changed during
# the copy, the attempt is repeated. A completed backup is published atomically
# only after checksums and archive validation succeed. Optional encrypted
# offsite upload uses an explicitly configured rclone remote.
set -euo pipefail

APP_ENV="${APP_ENV:-/etc/docforge/docforge.env}"
MIGRATE_ENV="${MIGRATE_ENV:-/etc/docforge/migrate.env}"
BACKUP_ROOT="${BACKUP_ROOT:-/var/backups/docforge}"
STATUS_FILE="${STATUS_FILE:-/var/lib/docforge/backup-status.json}"
RETENTION_DAYS="${RETENTION_DAYS:-14}"
RCLONE_REMOTE="${BACKUP_RCLONE_REMOTE:-}"
RCLONE_RETENTION_DAYS="${BACKUP_RCLONE_RETENTION_DAYS:-7}"
ATTEMPTS="${BACKUP_CONSISTENCY_ATTEMPTS:-3}"

if [[ ! -r "$APP_ENV" || ! -r "$MIGRATE_ENV" ]]; then
  echo "Missing $APP_ENV or $MIGRATE_ENV" >&2
  exit 1
fi

# shellcheck disable=SC1090
source "$APP_ENV"
# shellcheck disable=SC1090
source "$MIGRATE_ENV"

STAMP="$(date -u +%Y%m%dT%H%M%SZ)"
FINAL="$BACKUP_ROOT/$STAMP"
PARTIAL="$BACKUP_ROOT/.partial-$STAMP"
STARTED_AT="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
DOC_SUMMARY=""
DOC_COUNT=0
DB_BYTES=0
STORAGE_BYTES=0
OFFSITE_STATUS="disabled"
OFFSITE_DETAIL=""
STATUS_WRITTEN=0

write_status() {
  local status="$1"
  local message="${2:-}"
  local finished_at
  finished_at="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
  [[ -d "$(dirname "$STATUS_FILE")" ]] || mkdir -p "$(dirname "$STATUS_FILE")"
  local tmp="$STATUS_FILE.tmp.$$"
  printf '%s\n' \
    "{" \
    "  \"status\": \"$status\"," \
    "  \"message\": \"${message//\"/\\\"}\"," \
    "  \"started_at\": \"$STARTED_AT\"," \
    "  \"finished_at\": \"$finished_at\"," \
    "  \"local_path\": \"$FINAL\"," \
    "  \"documents\": $DOC_COUNT," \
    "  \"database_bytes\": $DB_BYTES," \
    "  \"storage_bytes\": $STORAGE_BYTES," \
    "  \"offsite\": \"$OFFSITE_STATUS\"," \
    "  \"offsite_detail\": \"${OFFSITE_DETAIL//\"/\\\"}\"," \
    "  \"documents_summary\": \"$DOC_SUMMARY\"" \
    "}" >"$tmp"
  chown root:docforge "$tmp"
  chmod 0640 "$tmp"
  mv -f "$tmp" "$STATUS_FILE"
  STATUS_WRITTEN=1
}

cleanup() {
  local code=$?
  rm -rf -- "$PARTIAL"
  if [[ $code -ne 0 && $STATUS_WRITTEN -eq 0 ]]; then
    write_status "failed" "backup exited with status $code" || true
  fi
  exit "$code"
}
trap cleanup EXIT

fail() {
  echo "Backup failed: $1" >&2
  write_status "failed" "$1" || true
  exit 1
}

# One backup at a time. The lock lives outside the storage tree.
install -d -m 0700 -o root -g root "$BACKUP_ROOT"
exec 9>"$BACKUP_ROOT/.backup.lock"
flock -n 9 || fail "another backup is already running"

if [[ -e "$FINAL" ]]; then
  fail "backup directory already exists: $FINAL"
fi
install -d -m 0700 -o root -g root "$PARTIAL"

export PGPASSWORD="$MIGRATE_DB_PASSWORD"
PSQL=(psql -h 127.0.0.1 -p "${DOCFORGE_DB_PORT:-5432}" -U docforge_owner
      -d "${DOCFORGE_DB_NAME:-docforge}" -v ON_ERROR_STOP=1 -At)

doc_summary() {
  "${PSQL[@]}" -c \
    "SELECT count(*) || ':' || COALESCE(md5(string_agg(storage_key, ',' ORDER BY storage_key)), '') FROM documents"
}

doc_count() {
  "${PSQL[@]}" -c "SELECT count(*) FROM documents"
}

# Reject the backup before writing when there is not enough room for a complete
# new copy plus a safety margin.
STORAGE_BYTES="$(du -sb "$DOCFORGE_STORAGE_ROOT" | cut -f1)"
DB_BYTES="$("${PSQL[@]}" -c "SELECT pg_database_size('${DOCFORGE_DB_NAME:-docforge}')")"
AVAILABLE="$(df -B1 --output=avail "$BACKUP_ROOT" | tail -1 | tr -d ' ')"
REQUIRED=$(( (STORAGE_BYTES + DB_BYTES) * 2 + 268435456 ))
if (( AVAILABLE < REQUIRED )); then
  fail "insufficient disk space: need ${REQUIRED} bytes, ${AVAILABLE} available"
fi

cd "$PARTIAL"

# Retry when documents change between the storage snapshot and the database
# dump. This avoids publishing a database that references missing files.
CONSISTENT=0
for attempt in $(seq 1 "$ATTEMPTS"); do
  rm -f storage.tar database.dump
  DOC_SUMMARY="$(doc_summary)"
  DOC_COUNT="$(doc_count)"

  tar --create --file storage.tar --one-file-system \
    -C "$(dirname "$DOCFORGE_STORAGE_ROOT")" \
    --exclude="$(basename "$DOCFORGE_STORAGE_ROOT")/tmp" \
    "$(basename "$DOCFORGE_STORAGE_ROOT")"

  pg_dump -h 127.0.0.1 -p "${DOCFORGE_DB_PORT:-5432}" -U docforge_owner \
    -d "${DOCFORGE_DB_NAME:-docforge}" -Fc -f database.dump

  AFTER_SUMMARY="$(doc_summary)"
  if [[ "$DOC_SUMMARY" == "$AFTER_SUMMARY" ]]; then
    CONSISTENT=1
    break
  fi
  echo "Documents changed during backup attempt $attempt; retrying." >&2
  sleep 5
done
if [[ $CONSISTENT -ne 1 ]]; then
  fail "documents kept changing during backup; no consistent snapshot was published"
fi
unset PGPASSWORD

# Configuration is secret-bearing; it stays inside the 0700 backup directory.
tar --create --file config.tar \
  /etc/docforge/docforge.env /etc/docforge/migrate.env \
  /etc/docforge/backup.env \
  /etc/systemd/system/docforge-api.service \
  /etc/systemd/system/docforge-worker.service \
  /etc/systemd/system/docforge-backup.service \
  /etc/systemd/system/docforge-backup.timer \
  /etc/nginx/sites-available/docforge.micutu.com \
  /etc/nginx/snippets/docforge-security.conf \
  /etc/nginx/conf.d/docforge-limits.conf

sha256sum database.dump storage.tar config.tar >sha256sums
sha256sum -c sha256sums >/dev/null
tar -tf storage.tar >/dev/null

if ! pg_restore -l database.dump >/dev/null; then
  fail "database dump failed archive validation"
fi

cat >manifest.json <<EOF
{
  "stamp": "$STAMP",
  "started_at": "$STARTED_AT",
  "finished_at": "$(date -u +%Y-%m-%dT%H:%M:%SZ)",
  "documents": $DOC_COUNT,
  "documents_summary": "$DOC_SUMMARY",
  "database_bytes": $DB_BYTES,
  "storage_bytes": $STORAGE_BYTES
}
EOF

# Publish only a fully validated backup.
mv -- "$PARTIAL" "$FINAL"
trap - EXIT

# Optional offsite copy. Use an explicitly configured remote (normally an
# encrypted rclone remote) and a DocForge-scoped folder.
if [[ -n "$RCLONE_REMOTE" ]]; then
  if ! command -v rclone >/dev/null 2>&1; then
    OFFSITE_STATUS="failed"
    OFFSITE_DETAIL="rclone is not installed"
  else
    REMOTE_FINAL="$RCLONE_REMOTE/$STAMP"
    if rclone copy "$FINAL" "$REMOTE_FINAL" --stats-one-line >/dev/null 2>&1 &&
       rclone check "$FINAL" "$REMOTE_FINAL" --one-way >/dev/null 2>&1; then
      OFFSITE_STATUS="uploaded"
      OFFSITE_DETAIL="$REMOTE_FINAL"
      # Only delete timestamped DocForge folders outside the retention window.
      CUTOFF="$(date -u -d "-${RCLONE_RETENTION_DAYS} days" +%Y%m%dT%H%M%SZ)"
      while IFS= read -r remote_dir; do
        remote_dir="${remote_dir%/}"
        [[ "$remote_dir" =~ ^[0-9]{8}T[0-9]{6}Z$ ]] || continue
        if [[ "$remote_dir" < "$CUTOFF" && "$remote_dir" != "$STAMP" ]]; then
          rclone purge "$RCLONE_REMOTE/$remote_dir" >/dev/null 2>&1 || true
        fi
      done < <(rclone lsf --dirs-only --format p "$RCLONE_REMOTE/" 2>/dev/null || true)
    else
      rclone purge "$REMOTE_FINAL" >/dev/null 2>&1 || true
      OFFSITE_STATUS="failed"
      OFFSITE_DETAIL="offsite copy or verification failed"
    fi
  fi
fi

# Keep completed local backups for the configured retention period.
find "$BACKUP_ROOT" -mindepth 1 -maxdepth 1 -type d \
  -name '20*T*Z' -mtime "+$RETENTION_DAYS" -exec rm -rf -- {} +

if [[ "$OFFSITE_STATUS" == "failed" ]]; then
  write_status "local_only" "local backup verified; offsite copy failed: $OFFSITE_DETAIL"
  echo "Backup written to $FINAL (offsite failed: $OFFSITE_DETAIL)" >&2
  exit 2
fi

write_status "success" "backup verified"
echo "Backup written to $FINAL"
