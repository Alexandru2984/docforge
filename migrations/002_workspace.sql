-- DocForge 1.2: persistent editor drafts, trash, worker leases, output attribution.

ALTER TABLE documents
    ADD COLUMN IF NOT EXISTS trashed_at timestamptz,
    ADD COLUMN IF NOT EXISTS source_job_id uuid REFERENCES jobs(id) ON DELETE SET NULL;
CREATE INDEX IF NOT EXISTS documents_trash_idx
    ON documents(owner_id, trashed_at) WHERE trashed_at IS NOT NULL;
CREATE INDEX IF NOT EXISTS documents_source_job_idx
    ON documents(source_job_id) WHERE source_job_id IS NOT NULL;

ALTER TABLE jobs
    ADD COLUMN IF NOT EXISTS lease_id uuid;
CREATE INDEX IF NOT EXISTS jobs_lease_idx ON jobs(lease_id) WHERE lease_id IS NOT NULL;

CREATE TABLE IF NOT EXISTS editor_drafts (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    owner_id uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    document_id uuid NOT NULL REFERENCES documents(id) ON DELETE CASCADE,
    name text NOT NULL,
    payload jsonb NOT NULL,
    page_count integer NOT NULL DEFAULT 0,
    version integer NOT NULL DEFAULT 1,
    created_at timestamptz NOT NULL DEFAULT now(),
    updated_at timestamptz NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS editor_drafts_owner_idx
    ON editor_drafts(owner_id, updated_at DESC);
CREATE INDEX IF NOT EXISTS editor_drafts_document_idx
    ON editor_drafts(document_id, updated_at DESC);

INSERT INTO settings (key, value) VALUES
    ('trash_retention_days', '30'::jsonb),
    ('max_editor_drafts', '20'::jsonb),
    ('max_draft_bytes', '8388608'::jsonb)
ON CONFLICT (key) DO NOTHING;

INSERT INTO schema_migrations (version) VALUES ('002_workspace')
ON CONFLICT DO NOTHING;
