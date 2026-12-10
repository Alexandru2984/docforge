#!/usr/bin/env bash
# Apply versioned migrations as the dedicated owner role and grant runtime
# privileges to the application role. Run as root after provision-db.sh.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MIGRATE_ENV="${MIGRATE_ENV:-/etc/docforge/migrate.env}"
APP_ENV="${APP_ENV:-/etc/docforge/docforge.env}"

if [[ ! -r "$MIGRATE_ENV" || ! -r "$APP_ENV" ]]; then
  echo "Missing $MIGRATE_ENV or $APP_ENV" >&2
  exit 1
fi

# shellcheck disable=SC1090
source "$MIGRATE_ENV"
# shellcheck disable=SC1090
source "$APP_ENV"

export PGPASSWORD="$MIGRATE_DB_PASSWORD"
DB_NAME="${DOCFORGE_DB_NAME:-docforge}"
HOST="${MIGRATE_DB_HOST:-127.0.0.1}"
PORT="${DOCFORGE_DB_PORT:-5432}"

PSQL=(psql -h "$HOST" -p "$PORT" -U docforge_owner -d "$DB_NAME" -v ON_ERROR_STOP=1 -X -q)

"${PSQL[@]}" -tAc "SELECT to_regclass('public.schema_migrations')" >/dev/null || true

for file in "$ROOT"/migrations/*.sql; do
  [[ -e "$file" ]] || continue
  version="$(basename "$file" .sql)"
  applied="$("${PSQL[@]}" -tAc "SELECT 1 FROM schema_migrations WHERE version='$version'" 2>/dev/null || true)"
  if [[ "$applied" == "1" ]]; then
    echo "Already applied: $version"
    continue
  fi
  echo "Applying: $version"
  "${PSQL[@]}" -1 -f "$file"
done

"${PSQL[@]}" <<'SQL'
GRANT SELECT, INSERT, UPDATE, DELETE ON ALL TABLES IN SCHEMA public TO docforge;
GRANT USAGE, SELECT ON ALL SEQUENCES IN SCHEMA public TO docforge;
ALTER DEFAULT PRIVILEGES FOR ROLE docforge_owner IN SCHEMA public
  GRANT SELECT, INSERT, UPDATE, DELETE ON TABLES TO docforge;
ALTER DEFAULT PRIVILEGES FOR ROLE docforge_owner IN SCHEMA public
  GRANT USAGE, SELECT ON SEQUENCES TO docforge;
SQL

unset PGPASSWORD
echo "Migrations complete."
