-- Keep the file manifest after job or account removal until reconciliation.
CREATE TABLE job_output_publications (
    lease_id uuid PRIMARY KEY,
    job_id uuid NOT NULL,
    keys jsonb NOT NULL CHECK (jsonb_typeof(keys) = 'array'),
    created_at timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX job_output_publications_created_idx
    ON job_output_publications (created_at, lease_id);

INSERT INTO schema_migrations (version) VALUES ('006_job_output_publications');
