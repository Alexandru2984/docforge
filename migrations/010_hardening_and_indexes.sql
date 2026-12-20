-- Additive hardening: missing query/FK/cleanup indexes, durable share-link
-- brute-force tracking, and validation constraints (NOT VALID so existing
-- rows never block deployment; safe to re-run).

ALTER TABLE share_links
    ADD COLUMN IF NOT EXISTS failed_attempts integer NOT NULL DEFAULT 0,
    ADD COLUMN IF NOT EXISTS locked_until timestamptz;

CREATE INDEX IF NOT EXISTS documents_parent_idx
    ON documents(parent_id) WHERE parent_id IS NOT NULL;
CREATE INDEX IF NOT EXISTS documents_folder_fk_idx
    ON documents(folder_id) WHERE folder_id IS NOT NULL;
CREATE INDEX IF NOT EXISTS documents_tags_gin_idx
    ON documents USING gin(tags);
CREATE INDEX IF NOT EXISTS documents_trash_expiry_idx
    ON documents(trashed_at) WHERE trashed_at IS NOT NULL;

CREATE INDEX IF NOT EXISTS jobs_running_heartbeat_idx
    ON jobs(heartbeat_at) WHERE status = 'running';
CREATE INDEX IF NOT EXISTS job_output_publications_job_idx
    ON job_output_publications(job_id);

CREATE INDEX IF NOT EXISTS sessions_expires_all_idx
    ON sessions(expires_at);
CREATE INDEX IF NOT EXISTS auth_tokens_expires_idx
    ON auth_tokens(expires_at);
CREATE INDEX IF NOT EXISTS invitations_expires_idx
    ON invitations(expires_at);
CREATE INDEX IF NOT EXISTS api_tokens_active_expires_idx
    ON api_tokens(expires_at) WHERE revoked_at IS NULL AND expires_at IS NOT NULL;

CREATE INDEX IF NOT EXISTS audit_log_actor_idx
    ON audit_log(actor_id, created_at DESC) WHERE actor_id IS NOT NULL;
CREATE INDEX IF NOT EXISTS audit_log_target_idx
    ON audit_log(target_type, target_id) WHERE target_id IS NOT NULL;
CREATE INDEX IF NOT EXISTS email_outbox_sent_idx
    ON email_outbox(created_at) WHERE sent_at IS NOT NULL;

CREATE INDEX IF NOT EXISTS organizer_drafts_document_idx
    ON organizer_drafts(document_id);
CREATE INDEX IF NOT EXISTS share_links_expires_idx
    ON share_links(expires_at) WHERE revoked_at IS NULL;

DO $$
BEGIN
    IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'documents_page_count_nonneg') THEN
        ALTER TABLE documents ADD CONSTRAINT documents_page_count_nonneg CHECK (page_count >= 0) NOT VALID;
    END IF;
    IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'documents_sha256_hex') THEN
        ALTER TABLE documents ADD CONSTRAINT documents_sha256_hex CHECK (sha256 ~ '^[0-9a-f]{64}$') NOT VALID;
    END IF;
    IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'users_totp_secret_present') THEN
        ALTER TABLE users ADD CONSTRAINT users_totp_secret_present CHECK (NOT totp_enabled OR totp_secret_enc IS NOT NULL) NOT VALID;
    END IF;
    IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'sessions_expires_after_created') THEN
        ALTER TABLE sessions ADD CONSTRAINT sessions_expires_after_created CHECK (expires_at > created_at) NOT VALID;
    END IF;
    IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'jobs_attempt_bounds') THEN
        ALTER TABLE jobs ADD CONSTRAINT jobs_attempt_bounds CHECK (attempt >= 0 AND max_attempts >= 1) NOT VALID;
    END IF;
    IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'email_outbox_attempts_nonneg') THEN
        ALTER TABLE email_outbox ADD CONSTRAINT email_outbox_attempts_nonneg CHECK (attempts >= 0) NOT VALID;
    END IF;
    IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'folders_name_nonempty') THEN
        ALTER TABLE folders ADD CONSTRAINT folders_name_nonempty CHECK (btrim(name) <> '') NOT VALID;
    END IF;
    IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'editor_drafts_version_pos') THEN
        ALTER TABLE editor_drafts ADD CONSTRAINT editor_drafts_version_pos CHECK (version >= 1) NOT VALID;
    END IF;
    IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'editor_drafts_page_count_nonneg') THEN
        ALTER TABLE editor_drafts ADD CONSTRAINT editor_drafts_page_count_nonneg CHECK (page_count >= 0) NOT VALID;
    END IF;
    IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'workflows_steps_array') THEN
        ALTER TABLE workflows ADD CONSTRAINT workflows_steps_array CHECK (jsonb_typeof(steps) = 'array') NOT VALID;
    END IF;
    IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'workflows_name_nonempty') THEN
        ALTER TABLE workflows ADD CONSTRAINT workflows_name_nonempty CHECK (btrim(name) <> '') NOT VALID;
    END IF;
    IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'totp_last_step_nonneg') THEN
        ALTER TABLE users ADD CONSTRAINT totp_last_step_nonneg CHECK (totp_last_step IS NULL OR totp_last_step >= 0) NOT VALID;
    END IF;
    IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'mfa_recovery_codes_hash_nonempty') THEN
        ALTER TABLE mfa_recovery_codes ADD CONSTRAINT mfa_recovery_codes_hash_nonempty CHECK (btrim(code_hash) <> '') NOT VALID;
    END IF;
    IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'share_links_downloads_le_max') THEN
        ALTER TABLE share_links ADD CONSTRAINT share_links_downloads_le_max CHECK (max_downloads IS NULL OR download_count <= max_downloads) NOT VALID;
    END IF;
    IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'share_links_expires_after_created') THEN
        ALTER TABLE share_links ADD CONSTRAINT share_links_expires_after_created CHECK (expires_at > created_at) NOT VALID;
    END IF;
    IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'share_links_token_hex') THEN
        ALTER TABLE share_links ADD CONSTRAINT share_links_token_hex CHECK (token_hash ~ '^[0-9a-f]{64}$') NOT VALID;
    END IF;
END $$;

INSERT INTO schema_migrations (version) VALUES ('010_hardening_and_indexes')
ON CONFLICT DO NOTHING;
