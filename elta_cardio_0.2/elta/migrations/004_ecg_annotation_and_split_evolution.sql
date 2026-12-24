-- ELTA ECG Extension — идемпотентная эволюция схемы для уже существующих БД.
-- Применяется поверх 001/002/003 (включая схему до коммита 0a6c470).
-- CREATE TABLE IF NOT EXISTS в 002 не изменяет существующие таблицы, поэтому
-- добавление source_payload, статуса UNKNOWN и снятие UNIQUE (split_id, subject_key)
-- выполняются явными ALTER/DO-блоками.

-- 1. Исходный payload аннотации (SCP-коды, значение, категория и т.п.).
ALTER TABLE elta.ecg_annotation
    ADD COLUMN IF NOT EXISTS source_payload JSONB NOT NULL DEFAULT '{}'::jsonb;

-- 2. Расширение CHECK для mapping_status: UNKNOWN означает «нет сведений»,
--    а не отрицательный диагноз. Имя старого ограничения может быть
--    autoregularным, поэтому ищем его по определению в pg_constraint.
DO $$
DECLARE
    c RECORD;
BEGIN
    FOR c IN
        SELECT conname FROM pg_constraint
        WHERE conrelid = 'elta.ecg_annotation'::regclass
          AND contype = 'c'
          AND pg_get_constraintdef(oid) LIKE '%mapping_status%'
    LOOP
        EXECUTE format('ALTER TABLE elta.ecg_annotation DROP CONSTRAINT %I', c.conname);
    END LOOP;
    ALTER TABLE elta.ecg_annotation
        ADD CONSTRAINT ecg_annotation_mapping_status_check
        CHECK (mapping_status IN ('MAPPED','REVIEW','UNMAPPED','UNKNOWN','CONFLICT'));

    FOR c IN
        SELECT conname FROM pg_constraint
        WHERE conrelid = 'elta.ecg_concept_map'::regclass
          AND contype = 'c'
          AND pg_get_constraintdef(oid) LIKE '%mapping_status%'
    LOOP
        EXECUTE format('ALTER TABLE elta.ecg_concept_map DROP CONSTRAINT %I', c.conname);
    END LOOP;
    ALTER TABLE elta.ecg_concept_map
        ADD CONSTRAINT ecg_concept_map_mapping_status_check
        CHECK (mapping_status IN ('MAPPED','REVIEW','UNMAPPED','UNKNOWN','CONFLICT'));
END $$;

-- 3. Один пациент может иметь несколько ЭКГ в одном fold: снимаем старый
--    UNIQUE (split_id, subject_key), оставляя PER-RECORD PRIMARY KEY и
--    триггер согласованности fold ниже.
DO $$
DECLARE
    c RECORD;
BEGIN
    FOR c IN
        SELECT conname FROM pg_constraint
        WHERE conrelid = 'elta.ecg_split_membership'::regclass
          AND contype = 'u'
          AND pg_get_constraintdef(oid) LIKE '%subject_key%'
    LOOP
        EXECUTE format('ALTER TABLE elta.ecg_split_membership DROP CONSTRAINT %I', c.conname);
    END LOOP;
END $$;

-- 4. Триггер согласованности исходного разбиения (идентичен 002).
DO $$
BEGIN
  IF NOT EXISTS (SELECT 1 FROM pg_proc WHERE proname='elta_check_split_patient_fold') THEN
    CREATE FUNCTION elta_check_split_patient_fold() RETURNS trigger AS $fn$
    BEGIN
      IF EXISTS (
        SELECT 1 FROM elta.ecg_split_membership m
        WHERE m.split_id = NEW.split_id
          AND m.subject_key = NEW.subject_key
          AND m.fold_number IS DISTINCT FROM NEW.fold_number
      ) THEN
        RAISE EXCEPTION 'patient assigned to conflicting folds in one split';
      END IF;
      RETURN NEW;
    END;
    $fn$ LANGUAGE plpgsql;
  END IF;
END $$;

DO $$
BEGIN
  IF NOT EXISTS (SELECT 1 FROM pg_trigger WHERE tgname='elta_split_fold_consistency') THEN
    CREATE TRIGGER elta_split_fold_consistency
      BEFORE INSERT OR UPDATE ON elta.ecg_split_membership
      FOR EACH ROW EXECUTE FUNCTION elta_check_split_patient_fold();
  END IF;
END $$;
