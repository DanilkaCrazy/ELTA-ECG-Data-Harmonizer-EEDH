-- ELTA ECG Extension — контролируемое расширение OMOP CDM.
-- Хранит сигналовую структуру и происхождение; не подменяет клинические таблицы OMOP.
-- Требуется PostgreSQL 15+ (UNIQUE NULLS NOT DISTINCT).

CREATE SCHEMA IF NOT EXISTS elta;

CREATE TABLE IF NOT EXISTS elta.cdm_profile (
    profile_name TEXT PRIMARY KEY CHECK (profile_name IN ('5.5', '5.4')),
    is_canonical BOOLEAN NOT NULL DEFAULT FALSE,
    notes TEXT
);

INSERT INTO elta.cdm_profile (profile_name, is_canonical, notes)
VALUES ('5.5', TRUE, 'Официальные DDL OHDSI OMOP CDM 5.5'),
       ('5.4', FALSE, 'Официальные DDL OHDSI OMOP CDM 5.4')
ON CONFLICT (profile_name) DO UPDATE SET is_canonical = EXCLUDED.is_canonical;

CREATE TABLE IF NOT EXISTS elta.terminology_snapshot (
    snapshot_id UUID PRIMARY KEY,
    vocabulary TEXT NOT NULL,
    edition TEXT,
    release_date DATE,
    rf2_path TEXT,
    license_info TEXT,
    sha256 BYTEA,
    registered_at TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS elta.ecg_dataset (
    dataset_id UUID PRIMARY KEY,
    source_name TEXT NOT NULL,
    dataset_version TEXT,
    license TEXT,
    doi TEXT,
    source_url TEXT,
    downloaded_at TIMESTAMPTZ,
    adapter_id TEXT NOT NULL,
    adapter_version TEXT NOT NULL,
    cdm_profile TEXT NOT NULL DEFAULT '5.5' CHECK (cdm_profile IN ('5.5', '5.4')),
    checksum_manifest BYTEA,
    UNIQUE NULLS NOT DISTINCT (source_name, dataset_version, adapter_version)
);

CREATE TABLE IF NOT EXISTS elta.ecg_source_record (
    source_record_id UUID PRIMARY KEY,
    dataset_id UUID NOT NULL REFERENCES elta.ecg_dataset(dataset_id),
    source_record_key TEXT NOT NULL,
    adapter_version TEXT NOT NULL,
    subject_key TEXT,
    source_sha256 BYTEA,
    source_representation TEXT NOT NULL CHECK (source_representation IN ('NATIVE_DIGITAL','DIGITIZED_FROM_IMAGE','SYNTHETIC')),
    signal_present BOOLEAN NOT NULL DEFAULT FALSE,
    annotations_present BOOLEAN NOT NULL DEFAULT FALSE,
    UNIQUE NULLS NOT DISTINCT (dataset_id, source_record_key, adapter_version)
);

CREATE INDEX IF NOT EXISTS ecg_source_record_dataset_idx ON elta.ecg_source_record(dataset_id);
CREATE INDEX IF NOT EXISTS ecg_source_record_sha_idx ON elta.ecg_source_record(source_sha256);
CREATE INDEX IF NOT EXISTS ecg_source_record_subject_idx ON elta.ecg_source_record(subject_key);

CREATE TABLE IF NOT EXISTS elta.ecg_signal (
    signal_id UUID PRIMARY KEY,
    source_record_id UUID NOT NULL REFERENCES elta.ecg_source_record(source_record_id),
    storage_uri TEXT NOT NULL,
    storage_format TEXT NOT NULL DEFAULT 'HDF5',
    schema_version INTEGER NOT NULL DEFAULT 1,
    channel_count INTEGER NOT NULL CHECK (channel_count > 0),
    sample_count BIGINT NOT NULL CHECK (sample_count > 0),
    native_fs_hz DOUBLE PRECISION,
    sample_representation TEXT NOT NULL CHECK (sample_representation IN ('RAW_DIGITAL_INT16','PHYSICAL_FLOAT32')),
    origin TEXT NOT NULL CHECK (origin IN ('SOURCE','DERIVED','RECONSTRUCTED')),
    axis_order TEXT NOT NULL DEFAULT 'channel,sample',
    import_fingerprint BYTEA NOT NULL,
    omop_procedure_occurrence_id BIGINT NULL REFERENCES procedure_occurrence(procedure_occurrence_id),
    UNIQUE (source_record_id, import_fingerprint)
);

CREATE INDEX IF NOT EXISTS ecg_signal_record_idx ON elta.ecg_signal(source_record_id);

CREATE TABLE IF NOT EXISTS elta.ecg_channel (
    channel_id UUID PRIMARY KEY,
    signal_id UUID NOT NULL REFERENCES elta.ecg_signal(signal_id),
    channel_index INTEGER NOT NULL CHECK (channel_index >= 0),
    source_name TEXT,
    canonical_lead TEXT,
    unit TEXT,
    gain DOUBLE PRECISION,
    adc_zero DOUBLE PRECISION,
    availability BOOLEAN NOT NULL DEFAULT TRUE,
    provenance_type TEXT NOT NULL CHECK (provenance_type IN ('MEASURED','DERIVED','RECONSTRUCTED')),
    UNIQUE (signal_id, channel_index)
);

CREATE TABLE IF NOT EXISTS elta.ecg_processing_run (
    run_id UUID PRIMARY KEY,
    input_signal_id UUID NOT NULL REFERENCES elta.ecg_signal(signal_id),
    output_signal_id UUID REFERENCES elta.ecg_signal(signal_id),
    operation TEXT NOT NULL,
    parameters JSONB NOT NULL DEFAULT '{}',
    adapter_version TEXT,
    algorithm_version TEXT NOT NULL,
    created_at TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS elta.ecg_annotation (
    annotation_id UUID PRIMARY KEY,
    source_record_id UUID NOT NULL REFERENCES elta.ecg_source_record(source_record_id),
    signal_id UUID REFERENCES elta.ecg_signal(signal_id),
    annotation_level TEXT NOT NULL CHECK (annotation_level IN ('RECORD','RHYTHM','BEAT','WAVEFORM','EVENT','QUALITY')),
    source_code TEXT NOT NULL,
    source_system TEXT NOT NULL,
    sample_index BIGINT,
    start_sample BIGINT,
    time_s DOUBLE PRECISION,
    duration_s DOUBLE PRECISION,
    lead TEXT,
    mapping_status TEXT NOT NULL DEFAULT 'UNMAPPED' CHECK (mapping_status IN ('MAPPED','REVIEW','UNMAPPED','UNKNOWN','CONFLICT')),
    target_standard_concept_id BIGINT,
    method TEXT,
    reviewer TEXT,
    valid_from TIMESTAMPTZ,
    source_payload JSONB NOT NULL DEFAULT '{}'
);

CREATE INDEX IF NOT EXISTS ecg_annotation_record_idx ON elta.ecg_annotation(source_record_id);
CREATE INDEX IF NOT EXISTS ecg_annotation_level_idx ON elta.ecg_annotation(annotation_level);

CREATE TABLE IF NOT EXISTS elta.ecg_event (
    event_id UUID PRIMARY KEY,
    source_record_id UUID NOT NULL REFERENCES elta.ecg_source_record(source_record_id),
    event_type TEXT NOT NULL,
    start_time_s DOUBLE PRECISION NOT NULL,
    end_time_s DOUBLE PRECISION,
    expert_decision TEXT
);

CREATE TABLE IF NOT EXISTS elta.ecg_segment (
    segment_id UUID PRIMARY KEY,
    signal_id UUID NOT NULL REFERENCES elta.ecg_signal(signal_id),
    start_sample BIGINT NOT NULL,
    end_sample BIGINT NOT NULL,
    profile_version TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS elta.ecg_derived_feature (
    feature_id UUID PRIMARY KEY,
    signal_id UUID NOT NULL REFERENCES elta.ecg_signal(signal_id),
    feature_code TEXT NOT NULL,
    value DOUBLE PRECISION,
    unit TEXT,
    algorithm TEXT NOT NULL,
    algorithm_version TEXT NOT NULL,
    lead TEXT
);

CREATE TABLE IF NOT EXISTS elta.ecg_concept_map (
    map_id UUID PRIMARY KEY,
    source_dataset TEXT NOT NULL,
    source_field TEXT NOT NULL,
    source_code TEXT NOT NULL,
    source_label TEXT,
    annotation_level TEXT CHECK (annotation_level IN ('RECORD','RHYTHM','BEAT','WAVEFORM','EVENT','QUALITY')),
    target_standard_concept_id BIGINT,
    target_domain TEXT,
    elta_code TEXT,
    mapping_status TEXT NOT NULL CHECK (mapping_status IN ('MAPPED','REVIEW','UNMAPPED','CONFLICT')),
    mapping_method TEXT NOT NULL CHECK (mapping_method IN ('MANUAL','RULE','LLM_ASSISTED')),
    mapping_version TEXT NOT NULL,
    snapshot_id UUID REFERENCES elta.terminology_snapshot(snapshot_id),
    approved_by TEXT,
    valid_from TIMESTAMPTZ,
    valid_to TIMESTAMPTZ,
    rationale TEXT,
    UNIQUE NULLS NOT DISTINCT (source_dataset, source_field, source_code, mapping_version)
);

CREATE TABLE IF NOT EXISTS elta.ecg_provenance (
    provenance_id UUID PRIMARY KEY,
    entity_type TEXT NOT NULL,
    entity_id UUID NOT NULL,
    source_uri TEXT,
    source_sha256 BYTEA,
    adapter_id TEXT,
    adapter_version TEXT,
    rule_version TEXT,
    cdm_profile TEXT,
    recorded_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    history JSONB NOT NULL DEFAULT '{}'
);

CREATE TABLE IF NOT EXISTS elta.ecg_dataset_split (
    split_id UUID PRIMARY KEY,
    dataset_id UUID NOT NULL REFERENCES elta.ecg_dataset(dataset_id),
    split_name TEXT NOT NULL,
    split_version TEXT NOT NULL,
    split_source TEXT NOT NULL,
    description TEXT,
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    UNIQUE (dataset_id, split_name, split_version)
);

CREATE TABLE IF NOT EXISTS elta.ecg_split_membership (
    split_id UUID NOT NULL REFERENCES elta.ecg_dataset_split(split_id),
    source_record_id UUID NOT NULL REFERENCES elta.ecg_source_record(source_record_id),
    subject_key TEXT,
    fold_number INTEGER,
    partition_name TEXT NOT NULL CHECK (partition_name IN ('TRAIN','VALIDATION','TEST','USER')),
    PRIMARY KEY (split_id, source_record_id)
);

-- Один пациент может иметь несколько записей в одном fold.
-- Запрещаем только противоречивое назначение разных fold для одного subject_key в рамках split.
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

COMMENT ON COLUMN elta.ecg_signal.omop_procedure_occurrence_id IS
    'Ссылка на procedure_occurrence официальной схемы OMOP; NULL если процедура не подтверждена источником';
COMMENT ON COLUMN elta.ecg_annotation.target_standard_concept_id IS
    'Стандартный concept_id; локальные термины хранятся в elta.ecg_concept_map.elta_code';
