-- Single-use second-factor recovery codes. Only keyed hashes are stored.
CREATE TABLE IF NOT EXISTS mfa_recovery_codes (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    user_id uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    code_hash text NOT NULL,
    created_at timestamptz NOT NULL DEFAULT now(),
    used_at timestamptz,
    UNIQUE (user_id, code_hash)
);
CREATE INDEX IF NOT EXISTS mfa_recovery_codes_unused_idx
    ON mfa_recovery_codes (user_id) WHERE used_at IS NULL;

INSERT INTO schema_migrations (version) VALUES ('008_mfa_recovery_codes');
