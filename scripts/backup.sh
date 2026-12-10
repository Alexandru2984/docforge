#!/usr/bin/env bash
# Project-scoped DocForge backup: database, private storage, configuration.
# Does not touch other applications. Run as root.
set -euo pipefail

APP_ENV="${APP_ENV:-/etc/docforge/docforge.env}"
MIGRATE_ENV="${MIGRATE_ENV:-/etc/docforge/migrate.env}"
BACKUP_ROOT="${BACKUP_ROOT:-/var/backups/docforge}"
RETENTION_DAYS="${RETENTION_DAYS:-14}"

if [[ ! -r "$APP_ENV" || ! -r "$MIGRATE_ENV" ]]; then
  echo "Missing $APP_ENV or $MIGRATE_ENV" >&2
  exit 1
fi

# shellcheck disable=SC1090
source "$APP_ENV"
# shellcheck disable=SC1090
source "$MIGRATE_ENV"

STAMP="$(date -u +%Y%m%dT%H%M%SZ)"
TARGET="$BACKUP_ROOT/$STAMP"
install -d -m 0700 -o root -g root "$TARGET"

export PGPASSWORD="$MIGRATE_DB_PASSWORD"
pg_dump -h 127.0.0.1 -p "${DOCFORGE_DB_PORT:-5432}" -U docforge_owner \
  -d "${DOCFORGE_DB_NAME:-docforge}" -Fc -f "$TARGET/database.dump"
unset PGPASSWORD

tar --create --file "$TARGET/storage.tar" --one-file-system \
  -C "$(dirname "$DOCFORGE_STORAGE_ROOT")" \
  --exclude="$(basename "$DOCFORGE_STORAGE_ROOT")/tmp" \
  "$(basename "$DOCFORGE_STORAGE_ROOT")"

# Configuration is secret-bearing; keep it inside the 0700 backup directory.
tar --create --file "$TARGET/config.tar" \
  /etc/docforge/docforge.env /etc/docforge/migrate.env \
  /etc/systemd/system/docforge-api.service \
  /etc/systemd/system/docforge-worker.service \
  /etc/systemd/system/docforge-backup.service \
  /etc/systemd/system/docforge-backup.timer \
  /etc/nginx/sites-available/docforge.micutu.com \
  /etc/nginx/snippets/docforge-security.conf \
  /etc/nginx/conf.d/docforge-limits.conf

( cd "$TARGET" && sha256sum database.dump storage.tar config.tar > sha256sums )

find "$BACKUP_ROOT" -mindepth 1 -maxdepth 1 -type d -mtime "+$RETENTION_DAYS" \
  -exec rm -rf -- {} +

echo "Backup written to $TARGET"
