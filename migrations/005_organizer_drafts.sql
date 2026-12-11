-- DocForge 1.4: persistent organizer drafts.

CREATE TABLE IF NOT EXISTS organizer_drafts (
    owner_id uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    document_id uuid NOT NULL REFERENCES documents(id) ON DELETE CASCADE,
    payload jsonb NOT NULL,
    updated_at timestamptz NOT NULL DEFAULT now(),
    PRIMARY KEY (owner_id, document_id)
);
CREATE INDEX IF NOT EXISTS organizer_drafts_updated_idx
    ON organizer_drafts(owner_id, updated_at DESC);

INSERT INTO schema_migrations (version) VALUES ('005_organizer_drafts')
ON CONFLICT DO NOTHING;
