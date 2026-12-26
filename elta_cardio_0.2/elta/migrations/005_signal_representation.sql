-- Представление сигнала (hr/lr/derived) — свойство ecg_signal, а не аннотаций.
-- Идентичность сигнала не должна зависеть от наличия диагностических меток.
ALTER TABLE elta.ecg_signal
    ADD COLUMN IF NOT EXISTS representation TEXT;

-- Перенос существующих значений из payload аннотаций (PTB-XL hr/lr).
UPDATE elta.ecg_signal s
   SET representation = (
       SELECT a.source_payload->>'variant'
       FROM elta.ecg_annotation a
       WHERE a.signal_id = s.signal_id
         AND a.source_payload ? 'variant'
       LIMIT 1
   )
 WHERE s.representation IS NULL;

UPDATE elta.ecg_signal
   SET representation = 'native'
 WHERE representation IS NULL OR representation = '';

ALTER TABLE elta.ecg_signal
    ALTER COLUMN representation SET NOT NULL;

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
        ADD CONSTRAINT ecg_signal_representation_check CHECK (representation <> '');
END $$;
