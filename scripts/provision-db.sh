#!/usr/bin/env bash
# Provision the dedicated DocForge database and least-privilege roles.
# Run as root. Reads passwords from root-only environment files; never prints
# them. Safe to run repeatedly.
set -euo pipefail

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

: "${MIGRATE_DB_PASSWORD:?MIGRATE_DB_PASSWORD missing}"

DB_NAME="${DOCFORGE_DB_NAME:-docforge}"
OWNER_ROLE=docforge_owner
APP_ROLE=docforge

sudo -u postgres psql -v ON_ERROR_STOP=1 \
  -v owner_pw="$MIGRATE_DB_PASSWORD" <<'SQL'
SELECT format('CREATE ROLE docforge_owner LOGIN PASSWORD %L', :'owner_pw')
WHERE NOT EXISTS (SELECT 1 FROM pg_roles WHERE rolname='docforge_owner') \gexec
SELECT format('CREATE ROLE docforge LOGIN')
WHERE NOT EXISTS (SELECT 1 FROM pg_roles WHERE rolname='docforge') \gexec
ALTER ROLE docforge_owner PASSWORD :'owner_pw';
ALTER ROLE docforge_owner NOSUPERUSER NOCREATEDB NOCREATEROLE NOREPLICATION NOBYPASSRLS;
ALTER ROLE docforge NOSUPERUSER NOCREATEDB NOCREATEROLE NOREPLICATION NOBYPASSRLS;
SELECT format('CREATE DATABASE %I OWNER docforge_owner', 'docforge')
WHERE NOT EXISTS (SELECT 1 FROM pg_database WHERE datname='docforge') \gexec
REVOKE ALL ON DATABASE docforge FROM PUBLIC;
GRANT CONNECT ON DATABASE docforge TO docforge;
GRANT CONNECT ON DATABASE docforge TO docforge_owner;
SQL

sudo -u postgres psql -v ON_ERROR_STOP=1 -d "$DB_NAME" <<'SQL'
REVOKE CREATE ON SCHEMA public FROM PUBLIC;
GRANT USAGE, CREATE ON SCHEMA public TO docforge_owner;
GRANT USAGE ON SCHEMA public TO docforge;
SQL

echo "DocForge database roles and database are ready."
