-- Журнал публикации HDF5 + регистрации в PostgreSQL.
-- Позволяет восстановить согласованность после аварийного завершения импорта.
CREATE TABLE IF NOT EXISTS elta.ecg_import_operation (
    operation_id UUID PRIMARY KEY,
    signal_id UUID,
    source_record_key TEXT,
    representation TEXT,
    temporary_uri TEXT,
    final_uri TEXT NOT NULL,
    fingerprint TEXT,
    content_sha256 TEXT,
    publication_status TEXT NOT NULL
        CHECK (publication_status IN ('PREPARING','VERIFIED','PUBLISHED','REGISTERED','FAILED','RECOVERY_REQUIRED')),
    detail TEXT,
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    verified_at TIMESTAMPTZ,
    published_at TIMESTAMPTZ,
    finished_at TIMESTAMPTZ
);

CREATE INDEX IF NOT EXISTS ecg_import_operation_status_idx
    ON elta.ecg_import_operation(publication_status, created_at);
CREATE INDEX IF NOT EXISTS ecg_import_operation_final_uri_idx
    ON elta.ecg_import_operation(final_uri);

-- Контролируемый словарь представлений сигнала.
DO $$
DECLARE
    c RECORD;
BEGIN
    FOR c IN
        SELECT conname FROM pg_constraint
        WHERE conrelid = 'elta.ecg_signal'::regclass
          AND contype = 'c'
          AND pg_get_constraintdef(oid) LIKE '%representation%'
    LOOP
        EXECUTE format('ALTER TABLE elta.ecg_signal DROP CONSTRAINT %I', c.conname);
    END LOOP;
    ALTER TABLE elta.ecg_signal
        ADD CONSTRAINT ecg_signal_representation_check
        CHECK (representation IN ('hr','lr','native','derived'));
END $$;
