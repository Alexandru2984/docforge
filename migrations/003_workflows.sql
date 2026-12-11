-- DocForge 1.4: reusable workflows and batch execution metadata.

CREATE TABLE IF NOT EXISTS workflows (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    owner_id uuid NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    name text NOT NULL,
    description text NOT NULL DEFAULT '',
    steps jsonb NOT NULL,
    created_at timestamptz NOT NULL DEFAULT now(),
    updated_at timestamptz NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS workflows_owner_idx
    ON workflows(owner_id, updated_at DESC);
CREATE INDEX IF NOT EXISTS jobs_workflow_idx
    ON jobs(owner_id, ((params->>'workflow_id')))
    WHERE kind = 'workflow';

INSERT INTO settings (key, value) VALUES
    ('max_workflows', '30'::jsonb)
ON CONFLICT (key) DO NOTHING;

INSERT INTO schema_migrations (version) VALUES ('003_workflows')
ON CONFLICT DO NOTHING;
