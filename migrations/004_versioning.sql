-- DocForge 1.4: stable document version groups and revision metadata.

ALTER TABLE documents
    ADD COLUMN IF NOT EXISTS version_group_id uuid,
    ADD COLUMN IF NOT EXISTS version_number integer NOT NULL DEFAULT 1,
    ADD COLUMN IF NOT EXISTS version_name text NOT NULL DEFAULT '',
    ADD COLUMN IF NOT EXISTS version_note text NOT NULL DEFAULT '',
    ADD COLUMN IF NOT EXISTS version_operation text NOT NULL DEFAULT '';

WITH RECURSIVE tree AS (
    SELECT id, id AS root, 1 AS depth
    FROM documents
    WHERE parent_id IS NULL
    UNION ALL
    SELECT d.id, tree.root, tree.depth + 1
    FROM documents d
    JOIN tree ON d.parent_id = tree.id
    WHERE tree.depth < 30
)
UPDATE documents d
SET version_group_id = tree.root
FROM tree
WHERE d.id = tree.id AND d.version_group_id IS NULL;

UPDATE documents SET version_group_id = id WHERE version_group_id IS NULL;

WITH numbered AS (
    SELECT id,
           row_number() OVER (
               PARTITION BY version_group_id
               ORDER BY created_at, id
           ) AS rn
    FROM documents
)
UPDATE documents d
SET version_number = numbered.rn
FROM numbered
WHERE d.id = numbered.id;

CREATE INDEX IF NOT EXISTS documents_version_group_idx
    ON documents(owner_id, version_group_id, version_number);

INSERT INTO settings (key, value) VALUES
    ('version_retention_count', '50'::jsonb)
ON CONFLICT (key) DO NOTHING;

INSERT INTO schema_migrations (version) VALUES ('004_versioning')
ON CONFLICT DO NOTHING;
