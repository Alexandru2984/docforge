#!/usr/bin/env bash
# Apply versioned migrations as the dedicated owner role and grant runtime
# privileges to the application role. Run as root after provision-db.sh.
set -euo pipefail
umask 077

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MIGRATE_ENV="${MIGRATE_ENV:-/etc/docforge/migrate.env}"
APP_ENV="${APP_ENV:-/etc/docforge/docforge.env}"
LOCK_FILE="${MIGRATE_LOCK_FILE:-/run/docforge-migrate.lock}"

check_env_file() {
  local file="$1"
  if [[ ! -r "$file" || -L "$file" ]]; then
    echo "Missing or unsafe env file: $file" >&2
    exit 1
  fi
  local mode
  mode="$(stat -c '%a' "$file")"
  if (( (8#$mode & 002) != 0 )); then
    echo "Refusing world-writable env file: $file ($mode)" >&2
    exit 1
  fi
}

check_env_file "$MIGRATE_ENV"
check_env_file "$APP_ENV"

# shellcheck disable=SC1090
source "$MIGRATE_ENV"
# shellcheck disable=SC1090
source "$APP_ENV"

exec 9>"$LOCK_FILE"
flock -x 9

DB_NAME="${DOCFORGE_DB_NAME:-docforge}"
HOST="${MIGRATE_DB_HOST:-127.0.0.1}"
PORT="${DOCFORGE_DB_PORT:-5432}"

PGPASS_FILE="$(mktemp)"
trap 'rm -f -- "$PGPASS_FILE"' EXIT
printf '%s:%s:%s:%s:%s\n' "$HOST" "$PORT" "$DB_NAME" "docforge_owner" "${MIGRATE_DB_PASSWORD//:/\\:}" >"$PGPASS_FILE"
chmod 0600 "$PGPASS_FILE"
export PGPASSFILE="$PGPASS_FILE"

PSQL=(psql -h "$HOST" -p "$PORT" -U docforge_owner -d "$DB_NAME" -v ON_ERROR_STOP=1 -X -q)

HAS_TABLE="$("${PSQL[@]}" -tAc "SELECT to_regclass('public.schema_migrations') IS NOT NULL")"

for file in "$ROOT"/migrations/*.sql; do
  [[ -e "$file" ]] || continue
  version="$(basename "$file" .sql)"
  if [[ "$HAS_TABLE" == "t" ]]; then
    applied="$("${PSQL[@]}" -tA -v ver="$version" -c "SELECT 1 FROM schema_migrations WHERE version = :'ver'")"
    if [[ "$applied" == "1" ]]; then
      echo "Already applied: $version"
      continue
    fi
  fi
  echo "Applying: $version"
  "${PSQL[@]}" -1 -f "$file"
  HAS_TABLE="t"
done

"${PSQL[@]}" <<'SQL'
GRANT SELECT, INSERT, UPDATE, DELETE ON ALL TABLES IN SCHEMA public TO docforge;
GRANT USAGE, SELECT ON ALL SEQUENCES IN SCHEMA public TO docforge;
-- Runtime roles must not modify migration history or rewrite historical audit/security rows.
REVOKE INSERT, UPDATE, DELETE ON TABLE public.schema_migrations FROM docforge;
REVOKE UPDATE ON TABLE public.audit_log, public.security_events FROM docforge;
ALTER DEFAULT PRIVILEGES FOR ROLE docforge_owner IN SCHEMA public
  GRANT SELECT, INSERT, UPDATE, DELETE ON TABLES TO docforge;
ALTER DEFAULT PRIVILEGES FOR ROLE docforge_owner IN SCHEMA public
  GRANT USAGE, SELECT ON SEQUENCES TO docforge;
SQL

echo "Migrations complete."
