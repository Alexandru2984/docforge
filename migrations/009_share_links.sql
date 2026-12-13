-- Public, revocable download links for single documents. Only a SHA-256 hash
-- of each 256-bit link token is stored; optional passwords use Argon2id.
CREATE TABLE IF NOT EXISTS share_links (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    user_id uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    document_id uuid NOT NULL REFERENCES documents(id) ON DELETE CASCADE,
    token_hash text NOT NULL UNIQUE,
    password_hash text,
    max_downloads integer CHECK (max_downloads IS NULL OR max_downloads BETWEEN 1 AND 10000),
    download_count integer NOT NULL DEFAULT 0 CHECK (download_count >= 0),
    expires_at timestamptz NOT NULL,
    revoked_at timestamptz,
    last_downloaded_at timestamptz,
    created_at timestamptz NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS share_links_user_idx ON share_links (user_id, created_at DESC);
CREATE INDEX IF NOT EXISTS share_links_document_idx ON share_links (document_id);

INSERT INTO schema_migrations (version) VALUES ('009_share_links');
