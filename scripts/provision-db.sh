#!/usr/bin/env bash
# Provision the dedicated DocForge database and least-privilege roles.
# Run as root. Reads passwords from root-only environment files; never prints
# them. Safe to run repeatedly.
set -euo pipefail
umask 077

MIGRATE_ENV="${MIGRATE_ENV:-/etc/docforge/migrate.env}"
APP_ENV="${APP_ENV:-/etc/docforge/docforge.env}"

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

: "${MIGRATE_DB_PASSWORD:?MIGRATE_DB_PASSWORD missing}"

DB_NAME="${DOCFORGE_DB_NAME:-docforge}"
if [[ ! "$DB_NAME" =~ ^[a-zA-Z_][a-zA-Z0-9_]*$ ]]; then
  echo "Invalid DOCFORGE_DB_NAME: $DB_NAME" >&2
  exit 1
fi

SQL_FILE="$(mktemp)"
trap 'rm -f -- "$SQL_FILE"' EXIT
# Escape single quotes for SQL literal without exposing the password in argv.
ESCAPED_PW="${MIGRATE_DB_PASSWORD//\'/\'\'}"
cat >"$SQL_FILE" <<SQL
SELECT format('CREATE ROLE docforge_owner LOGIN PASSWORD %L', '${ESCAPED_PW}')
WHERE NOT EXISTS (SELECT 1 FROM pg_roles WHERE rolname='docforge_owner') \gexec
SELECT format('CREATE ROLE docforge LOGIN')
WHERE NOT EXISTS (SELECT 1 FROM pg_roles WHERE rolname='docforge') \gexec
ALTER ROLE docforge_owner PASSWORD '${ESCAPED_PW}';
ALTER ROLE docforge_owner NOSUPERUSER NOCREATEDB NOCREATEROLE NOREPLICATION NOBYPASSRLS;
ALTER ROLE docforge NOSUPERUSER NOCREATEDB NOCREATEROLE NOREPLICATION NOBYPASSRLS;
SELECT format('CREATE DATABASE %I OWNER docforge_owner', '${DB_NAME}')
WHERE NOT EXISTS (SELECT 1 FROM pg_database WHERE datname='${DB_NAME}') \gexec
REVOKE ALL ON DATABASE "${DB_NAME}" FROM PUBLIC;
GRANT CONNECT ON DATABASE "${DB_NAME}" TO docforge;
GRANT CONNECT ON DATABASE "${DB_NAME}" TO docforge_owner;
SQL
chmod 0600 "$SQL_FILE"
sudo -u postgres psql -v ON_ERROR_STOP=1 -f - <"$SQL_FILE"

sudo -u postgres psql -v ON_ERROR_STOP=1 -d "$DB_NAME" <<'SQL'
REVOKE CREATE ON SCHEMA public FROM PUBLIC;
GRANT USAGE, CREATE ON SCHEMA public TO docforge_owner;
GRANT USAGE ON SCHEMA public TO docforge;
SQL

echo "DocForge database roles and database are ready."
