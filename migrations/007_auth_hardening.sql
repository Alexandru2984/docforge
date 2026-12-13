-- Second-factor replay protection and per-session failure accounting.
ALTER TABLE users ADD COLUMN IF NOT EXISTS totp_last_step bigint;
ALTER TABLE sessions ADD COLUMN IF NOT EXISTS mfa_failures integer NOT NULL DEFAULT 0
    CHECK (mfa_failures >= 0);

INSERT INTO schema_migrations (version) VALUES ('007_auth_hardening');
