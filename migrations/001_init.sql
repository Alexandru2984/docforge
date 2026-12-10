-- DocForge initial schema.
-- Applied by scripts/migrate.sh as the dedicated database owner role.

CREATE EXTENSION IF NOT EXISTS pgcrypto;
CREATE EXTENSION IF NOT EXISTS citext;

CREATE TABLE IF NOT EXISTS schema_migrations (
    version text PRIMARY KEY,
    applied_at timestamptz NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS users (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    email citext NOT NULL UNIQUE,
    password_hash text NOT NULL,
    display_name text NOT NULL DEFAULT '',
    role text NOT NULL DEFAULT 'user' CHECK (role IN ('user', 'admin')),
    status text NOT NULL DEFAULT 'active' CHECK (status IN ('active', 'disabled')),
    email_verified boolean NOT NULL DEFAULT false,
    totp_secret_enc text,
    totp_enabled boolean NOT NULL DEFAULT false,
    storage_quota_bytes bigint NOT NULL DEFAULT 2147483648 CHECK (storage_quota_bytes > 0),
    created_at timestamptz NOT NULL DEFAULT now(),
    updated_at timestamptz NOT NULL DEFAULT now(),
    last_login_at timestamptz
);

CREATE TABLE IF NOT EXISTS sessions (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    user_id uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    token_hash text NOT NULL UNIQUE,
    csrf_hash text NOT NULL,
    mfa_pending boolean NOT NULL DEFAULT false,
    ip inet,
    user_agent text NOT NULL DEFAULT '',
    created_at timestamptz NOT NULL DEFAULT now(),
    last_seen_at timestamptz NOT NULL DEFAULT now(),
    expires_at timestamptz NOT NULL,
    revoked_at timestamptz
);
CREATE INDEX IF NOT EXISTS sessions_user_idx ON sessions(user_id, created_at DESC);
CREATE INDEX IF NOT EXISTS sessions_expiry_idx ON sessions(expires_at) WHERE revoked_at IS NULL;

CREATE TABLE IF NOT EXISTS auth_tokens (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    user_id uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    kind text NOT NULL CHECK (kind IN ('verify_email', 'reset_password')),
    token_hash text NOT NULL UNIQUE,
    created_at timestamptz NOT NULL DEFAULT now(),
    expires_at timestamptz NOT NULL,
    used_at timestamptz
);
CREATE INDEX IF NOT EXISTS auth_tokens_user_idx ON auth_tokens(user_id, kind);

CREATE TABLE IF NOT EXISTS invitations (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    email citext NOT NULL,
    token_hash text NOT NULL UNIQUE,
    invited_by uuid REFERENCES users(id) ON DELETE SET NULL,
    created_at timestamptz NOT NULL DEFAULT now(),
    expires_at timestamptz NOT NULL,
    used_at timestamptz,
    used_by uuid REFERENCES users(id) ON DELETE SET NULL
);
CREATE INDEX IF NOT EXISTS invitations_email_idx ON invitations(email);

CREATE TABLE IF NOT EXISTS api_tokens (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    user_id uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    name text NOT NULL,
    prefix text NOT NULL,
    token_hash text NOT NULL UNIQUE,
    scopes text[] NOT NULL DEFAULT ARRAY['documents:read','documents:write','jobs:read','jobs:write'],
    created_at timestamptz NOT NULL DEFAULT now(),
    last_used_at timestamptz,
    expires_at timestamptz,
    revoked_at timestamptz
);
CREATE INDEX IF NOT EXISTS api_tokens_user_idx ON api_tokens(user_id, created_at DESC);

CREATE TABLE IF NOT EXISTS security_events (
    id bigserial PRIMARY KEY,
    user_id uuid REFERENCES users(id) ON DELETE SET NULL,
    kind text NOT NULL,
    ip inet,
    user_agent text NOT NULL DEFAULT '',
    detail jsonb NOT NULL DEFAULT '{}'::jsonb,
    created_at timestamptz NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS security_events_user_idx ON security_events(user_id, created_at DESC);
CREATE INDEX IF NOT EXISTS security_events_time_idx ON security_events(created_at DESC);

CREATE TABLE IF NOT EXISTS folders (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    owner_id uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    name text NOT NULL,
    created_at timestamptz NOT NULL DEFAULT now(),
    UNIQUE (owner_id, name)
);

CREATE TABLE IF NOT EXISTS documents (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    owner_id uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    folder_id uuid REFERENCES folders(id) ON DELETE SET NULL,
    name text NOT NULL,
    mime text NOT NULL,
    size_bytes bigint NOT NULL CHECK (size_bytes >= 0),
    sha256 text NOT NULL,
    storage_key text NOT NULL UNIQUE,
    kind text NOT NULL DEFAULT 'original' CHECK (kind IN ('original', 'output')),
    parent_id uuid REFERENCES documents(id) ON DELETE SET NULL,
    page_count integer NOT NULL DEFAULT 0,
    status text NOT NULL DEFAULT 'processing' CHECK (status IN ('processing', 'ready', 'error')),
    error text,
    analysis jsonb NOT NULL DEFAULT '{}'::jsonb,
    thumb_key text,
    is_favorite boolean NOT NULL DEFAULT false,
    tags text[] NOT NULL DEFAULT '{}',
    temporary boolean NOT NULL DEFAULT false,
    expires_at timestamptz,
    created_at timestamptz NOT NULL DEFAULT now(),
    updated_at timestamptz NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS documents_owner_idx ON documents(owner_id, created_at DESC);
CREATE INDEX IF NOT EXISTS documents_owner_folder_idx ON documents(owner_id, folder_id);
CREATE INDEX IF NOT EXISTS documents_expiry_idx ON documents(expires_at) WHERE expires_at IS NOT NULL;
CREATE INDEX IF NOT EXISTS documents_name_idx ON documents(owner_id, lower(name));

CREATE TABLE IF NOT EXISTS jobs (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    owner_id uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    kind text NOT NULL,
    status text NOT NULL DEFAULT 'queued'
        CHECK (status IN ('queued', 'running', 'succeeded', 'failed', 'canceled')),
    progress integer NOT NULL DEFAULT 0 CHECK (progress BETWEEN 0 AND 100),
    params jsonb NOT NULL DEFAULT '{}'::jsonb,
    input_ids uuid[] NOT NULL DEFAULT '{}',
    output_ids uuid[] NOT NULL DEFAULT '{}',
    result jsonb NOT NULL DEFAULT '{}'::jsonb,
    error text,
    error_code text,
    internal boolean NOT NULL DEFAULT false,
    attempt integer NOT NULL DEFAULT 0,
    max_attempts integer NOT NULL DEFAULT 2,
    cancel_requested boolean NOT NULL DEFAULT false,
    worker_id text,
    created_at timestamptz NOT NULL DEFAULT now(),
    started_at timestamptz,
    heartbeat_at timestamptz,
    finished_at timestamptz,
    expires_at timestamptz
);
CREATE INDEX IF NOT EXISTS jobs_queue_idx ON jobs(created_at) WHERE status = 'queued';
CREATE INDEX IF NOT EXISTS jobs_owner_idx ON jobs(owner_id, created_at DESC);
CREATE INDEX IF NOT EXISTS jobs_running_idx ON jobs(started_at) WHERE status = 'running';
CREATE INDEX IF NOT EXISTS jobs_expiry_idx ON jobs(expires_at) WHERE expires_at IS NOT NULL;

CREATE TABLE IF NOT EXISTS job_secrets (
    job_id uuid PRIMARY KEY REFERENCES jobs(id) ON DELETE CASCADE,
    secret_enc text NOT NULL,
    created_at timestamptz NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS settings (
    key text PRIMARY KEY,
    value jsonb NOT NULL,
    updated_at timestamptz NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS audit_log (
    id bigserial PRIMARY KEY,
    actor_id uuid REFERENCES users(id) ON DELETE SET NULL,
    action text NOT NULL,
    target_type text,
    target_id text,
    detail jsonb NOT NULL DEFAULT '{}'::jsonb,
    ip inet,
    created_at timestamptz NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS audit_log_time_idx ON audit_log(created_at DESC);

CREATE TABLE IF NOT EXISTS email_outbox (
    id bigserial PRIMARY KEY,
    recipient citext NOT NULL,
    subject text NOT NULL,
    body text NOT NULL,
    created_at timestamptz NOT NULL DEFAULT now(),
    sent_at timestamptz,
    attempts integer NOT NULL DEFAULT 0,
    last_error text
);
CREATE INDEX IF NOT EXISTS email_outbox_pending_idx ON email_outbox(created_at) WHERE sent_at IS NULL;

INSERT INTO settings (key, value) VALUES
    ('registration_mode', '"invite"'::jsonb),
    ('require_email_verification', 'false'::jsonb),
    ('max_upload_bytes', '104857600'::jsonb),
    ('user_quota_bytes', '2147483648'::jsonb),
    ('job_timeout_seconds', '300'::jsonb),
    ('max_pages', '2000'::jsonb),
    ('max_image_pixels', '50000000'::jsonb),
    ('max_active_jobs_per_user', '3'::jsonb),
    ('temporary_upload_ttl_hours', '24'::jsonb),
    ('temporary_output_ttl_hours', '168'::jsonb),
    ('features', '{"ocr":true,"office_convert":true,"redaction":true,"encryption":true,"editor":true,"comparison":true,"signatures":true}'::jsonb)
ON CONFLICT (key) DO NOTHING;

INSERT INTO schema_migrations (version) VALUES ('001_init')
ON CONFLICT DO NOTHING;
