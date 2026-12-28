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
umask 077

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
APP_ENV="${APP_ENV:-/etc/docforge/docforge.env}"
MIGRATE_ENV="${MIGRATE_ENV:-/etc/docforge/migrate.env}"
BACKUP_ROOT="${BACKUP_ROOT:-/var/backups/docforge}"
STATUS_FILE="${STATUS_FILE:-/var/lib/docforge/backup-status.json}"
RETENTION_DAYS="${RETENTION_DAYS:-14}"
RCLONE_REMOTE="${BACKUP_RCLONE_REMOTE:-}"
RCLONE_RETENTION_DAYS="${BACKUP_RCLONE_RETENTION_DAYS:-7}"
ALLOW_UNENCRYPTED_REMOTE="${BACKUP_ALLOW_UNENCRYPTED_REMOTE:-0}"
ATTEMPTS="${BACKUP_CONSISTENCY_ATTEMPTS:-3}"
CONFIG_ROOT="${BACKUP_CONFIG_ROOT:-/}"
LOCAL_COPY=0
if [[ ${1:-} == "--local-copy" && $# -eq 1 ]]; then
  LOCAL_COPY=1
  RCLONE_REMOTE=""
elif (( $# != 0 )); then
  echo "Usage: backup.sh [--local-copy]" >&2
  exit 2
fi

check_env_file() {
  local file="$1"
  if [[ ! -r "$file" || -L "$file" ]]; then
    echo "Missing or unsafe env file: $file" >&2
    exit 1
  fi
  local mode
  mode="$(stat -c '%a' "$file")"
  if [[ $(stat -c '%u' "$file") != 0 ]] || (( (8#$mode & 022) != 0 )); then
    echo "Refusing world-writable env file: $file ($mode)" >&2
    exit 1
  fi
}

check_env_file "$APP_ENV"
check_env_file "$MIGRATE_ENV"

# shellcheck disable=SC1090
source "$APP_ENV"
# shellcheck disable=SC1090
source "$MIGRATE_ENV"

STAMP="$(date -u +%Y%m%dT%H%M%SZ)"
FINAL="$BACKUP_ROOT/$STAMP"
PARTIAL=""
STARTED_AT="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
DOC_SUMMARY=""
DOC_COUNT=0
DB_BYTES=0
STORAGE_BYTES=0
OFFSITE_STATUS="disabled"
OFFSITE_DETAIL=""
STATUS_WRITTEN=0
PGPASS_FILE=""

write_status() {
  local status="$1"
  local message="${2:-}"
  local finished_at
  finished_at="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
  local status_dir
  status_dir="$(dirname "$STATUS_FILE")"
  [[ -d "$status_dir" ]] || mkdir -p "$status_dir"
  if [[ -L "$STATUS_FILE" ]]; then
    echo "Refusing to write status through symlink: $STATUS_FILE" >&2
    return 1
  fi
  # The runtime user can write to the status directory, so create the file there
  # exclusively and touch it only through its descriptor. It cannot be staged in
  # the backup directory: systemd mounts each ReadWritePaths entry separately, and
  # a rename across mounts fails.
  /usr/bin/python3 -I -c '
import grp, json, os, secrets, sys
out = {
  "status": sys.argv[1],
  "message": sys.argv[2],
  "started_at": sys.argv[3],
  "finished_at": sys.argv[4],
  "local_path": sys.argv[5],
  "documents": int(sys.argv[6] or 0),
  "database_bytes": int(sys.argv[7] or 0),
  "storage_bytes": int(sys.argv[8] or 0),
  "offsite": sys.argv[9],
  "offsite_detail": sys.argv[10],
  "documents_summary": sys.argv[11],
}
folder, name = os.path.split(sys.argv[12])
directory = os.open(folder, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
temporary = f".{name}.{secrets.token_hex(8)}"
descriptor = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600, dir_fd=directory)
try:
    with os.fdopen(descriptor, "w") as handle:
        handle.write(json.dumps(out, indent=2) + "\n")
        handle.flush()
        os.fchown(handle.fileno(), 0, grp.getgrnam("docforge").gr_gid)
        os.fchmod(handle.fileno(), 0o640)
    # Replaces the directory entry without following a symlink at the target.
    os.replace(temporary, name, src_dir_fd=directory, dst_dir_fd=directory)
except BaseException:
    os.unlink(temporary, dir_fd=directory)
    raise
' "$status" "$message" "$STARTED_AT" "$finished_at" "$FINAL" \
  "$DOC_COUNT" "$DB_BYTES" "$STORAGE_BYTES" "$OFFSITE_STATUS" \
  "$OFFSITE_DETAIL" "$DOC_SUMMARY" "$STATUS_FILE"
  STATUS_WRITTEN=1
}

cleanup() {
  local code=$?
  if [[ -n "$PGPASS_FILE" && -f "$PGPASS_FILE" ]]; then
    rm -f -- "$PGPASS_FILE"
  fi
  if [[ -n "$PARTIAL" && -d "$PARTIAL" ]]; then
    rm -rf -- "$PARTIAL"
  fi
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
flock -n 9 || { echo "Another backup is already running" >&2; trap - EXIT; exit 1; }

if [[ -e "$FINAL" ]]; then
  fail "backup directory already exists: $FINAL"
fi
PARTIAL="$(mktemp -d "$BACKUP_ROOT/.partial-$STAMP.XXXXXXXX")"

DB_HOST="${MIGRATE_DB_HOST:-127.0.0.1}"
DB_PORT="${DOCFORGE_DB_PORT:-5432}"
DB_NAME="${DOCFORGE_DB_NAME:-docforge}"
PGPASS_FILE="$(mktemp "$PARTIAL/.pgpass.XXXXXXXX")"
printf '%s:%s:%s:%s:%s\n' "$DB_HOST" "$DB_PORT" "$DB_NAME" "docforge_owner" "${MIGRATE_DB_PASSWORD//:/\\:}" >"$PGPASS_FILE"
chmod 0600 "$PGPASS_FILE"
export PGPASSFILE="$PGPASS_FILE"

PSQL=(psql -X -h "$DB_HOST" -p "$DB_PORT" -U docforge_owner
      -d "$DB_NAME" -v ON_ERROR_STOP=1 -At)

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
DB_BYTES="$("${PSQL[@]}" -c "SELECT pg_database_size(current_database())")"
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

  if ! tar --create --file storage.tar --one-file-system \
    -C "$(dirname "$DOCFORGE_STORAGE_ROOT")" \
    --exclude="$(basename "$DOCFORGE_STORAGE_ROOT")/tmp" \
    "$(basename "$DOCFORGE_STORAGE_ROOT")"; then
    echo "Storage changed or could not be read during backup attempt $attempt." >&2
    continue
  fi

  pg_dump -h "${MIGRATE_DB_HOST:-127.0.0.1}" -p "${DOCFORGE_DB_PORT:-5432}" -U docforge_owner \
    -d "${DOCFORGE_DB_NAME:-docforge}" -Fc -f database.dump

  AFTER_SUMMARY="$(doc_summary)"
  if [[ "$DOC_SUMMARY" == "$AFTER_SUMMARY" ]] &&
     pg_restore --data-only --table=documents --file=- database.dump |
       /usr/bin/python3 "$SCRIPT_DIR/verify-backup.py" storage.tar "$(basename "$DOCFORGE_STORAGE_ROOT")"; then
    CONSISTENT=1
    break
  fi
  echo "Documents changed during backup attempt $attempt; retrying." >&2
  sleep 5
done
if [[ $CONSISTENT -ne 1 ]]; then
  fail "documents kept changing during backup; no consistent snapshot was published"
fi
rm -f -- "$PGPASS_FILE"
PGPASS_FILE=""
unset PGPASSFILE

# Configuration is secret-bearing; it stays inside the 0700 backup directory.
config=(
  etc/docforge/docforge.env etc/docforge/migrate.env
  etc/systemd/system/docforge-api.service
  etc/systemd/system/docforge-worker.service
  etc/systemd/system/docforge-backup.service
  etc/systemd/system/docforge-backup.timer
  etc/nginx/sites-available/docforge.micutu.com
  etc/nginx/snippets/docforge-security.conf
  etc/nginx/conf.d/docforge-limits.conf
)
if [[ -f "$CONFIG_ROOT/etc/docforge/backup.env" ]]; then
  config+=(etc/docforge/backup.env)
fi
tar --create --file config.tar -C "$CONFIG_ROOT" -- "${config[@]}"

sha256sum database.dump storage.tar config.tar >sha256sums
sha256sum -c sha256sums >/dev/null
tar -tf storage.tar >/dev/null
tar -tf config.tar >/dev/null

if ! pg_restore -l database.dump >/dev/null; then
  fail "database dump failed archive validation"
fi

/usr/bin/python3 -c '
import json, sys
out = {
  "stamp": sys.argv[1],
  "started_at": sys.argv[2],
  "finished_at": sys.argv[3],
  "documents": int(sys.argv[4] or 0),
  "documents_summary": sys.argv[5],
  "database_bytes": int(sys.argv[6] or 0),
  "storage_bytes": int(sys.argv[7] or 0),
}
print(json.dumps(out, indent=2))
' "$STAMP" "$STARTED_AT" "$(date -u +%Y-%m-%dT%H:%M:%SZ)" "$DOC_COUNT" \
  "$DOC_SUMMARY" "$DB_BYTES" "$STORAGE_BYTES" >manifest.json

# Publish only a fully validated backup; keep cleanup trap active for offsite/retention.
mv -T -- "$PARTIAL" "$FINAL"
PARTIAL=""

if (( LOCAL_COPY )); then
  write_status "success" "local backup verified"
  echo "Local backup written to $FINAL"
  exit 0
fi

# Optional offsite copy. Require an encrypted rclone crypt remote unless
# explicitly overridden.
if [[ -n "$RCLONE_REMOTE" ]]; then
  if ! command -v rclone >/dev/null 2>&1; then
    OFFSITE_STATUS="failed"
    OFFSITE_DETAIL="rclone is not installed"
  else
    REMOTE_NAME="${RCLONE_REMOTE%%:*}"
    REMOTE_TYPE="$(rclone listremotes --long 2>/dev/null | awk -v r="${REMOTE_NAME}:" '$1==r{print $2}' || true)"
    if [[ "$REMOTE_TYPE" != "crypt" && "$ALLOW_UNENCRYPTED_REMOTE" != "1" ]]; then
      OFFSITE_STATUS="failed"
      OFFSITE_DETAIL="refusing non-crypt remote '$REMOTE_NAME' (type: ${REMOTE_TYPE:-unknown})"
    else
      REMOTE_FINAL="$RCLONE_REMOTE/$STAMP"
      if rclone copy "$FINAL" "$REMOTE_FINAL" --stats-one-line >/dev/null 2>&1 &&
         rclone check "$FINAL" "$REMOTE_FINAL" --one-way >/dev/null 2>&1; then
        OFFSITE_STATUS="uploaded"
        OFFSITE_DETAIL="$REMOTE_FINAL"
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
fi

# Keep completed local backups for the configured retention period.
find "$BACKUP_ROOT" -mindepth 1 -maxdepth 1 -type d \
  -regextype posix-extended -regex '.*/[0-9]{8}T[0-9]{6}Z' \
  -mtime "+$RETENTION_DAYS" -exec rm -rf -- {} +

if [[ "$OFFSITE_STATUS" == "failed" ]]; then
  write_status "local_only" "local backup verified; offsite copy failed: $OFFSITE_DETAIL"
  echo "Backup written to $FINAL (offsite failed: $OFFSITE_DETAIL)" >&2
  exit 2
fi

write_status "success" "backup verified"
echo "Backup written to $FINAL"
