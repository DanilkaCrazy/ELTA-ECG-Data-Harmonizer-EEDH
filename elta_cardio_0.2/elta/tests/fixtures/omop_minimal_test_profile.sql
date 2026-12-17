-- Тестовый профиль OMOP_MINIMAL_TEST_PROFILE, НЕ полноценный OMOP CDM.
-- Используется только для быстрых локальных проверок. Для реального OHDSI-совместимого
-- развёртывания применяйте официальные DDL из vendor/ohdsi/ через migrations/001_omop_cdm55.sql.
-- Версия модели фиксируется явно; ECG-IR не зависит от неё.

CREATE SCHEMA IF NOT EXISTS omop;

CREATE TABLE IF NOT EXISTS omop.cdm_profile (
    profile_name TEXT PRIMARY KEY CHECK (profile_name IN ('5.5', '5.4')),
    is_canonical BOOLEAN NOT NULL DEFAULT FALSE,
    notes TEXT
);

INSERT INTO omop.cdm_profile (profile_name, is_canonical, notes)
VALUES ('5.5', TRUE, 'Канонический профиль OHDSI OMOP CDM 5.5')
ON CONFLICT (profile_name) DO UPDATE SET is_canonical = EXCLUDED.is_canonical;

CREATE TABLE IF NOT EXISTS omop.concept (
    concept_id INTEGER PRIMARY KEY,
    concept_name TEXT NOT NULL,
    domain_id TEXT NOT NULL,
    vocabulary_id TEXT NOT NULL,
    standard_concept TEXT,
    concept_code TEXT
);

CREATE TABLE IF NOT EXISTS omop.person (
    person_id BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    gender_concept_id INTEGER NOT NULL REFERENCES omop.concept(concept_id),
    year_of_birth INTEGER NOT NULL,
    race_concept_id INTEGER NOT NULL,
    ethnicity_concept_id INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS omop.procedure_occurrence (
    procedure_occurrence_id BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    person_id BIGINT NOT NULL REFERENCES omop.person(person_id),
    procedure_date DATE NOT NULL,
    procedure_concept_id INTEGER NOT NULL REFERENCES omop.concept(concept_id)
);

CREATE TABLE IF NOT EXISTS omop.condition_occurrence (
    condition_occurrence_id BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    person_id BIGINT NOT NULL REFERENCES omop.person(person_id),
    condition_concept_id INTEGER NOT NULL REFERENCES omop.concept(concept_id),
    condition_start_date DATE NOT NULL
);

CREATE TABLE IF NOT EXISTS omop.measurement (
    measurement_id BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    person_id BIGINT NOT NULL REFERENCES omop.person(person_id),
    measurement_concept_id INTEGER NOT NULL REFERENCES omop.concept(concept_id),
    measurement_date DATE NOT NULL,
    value_as_number DOUBLE PRECISION,
    unit_concept_id INTEGER,
    measurement_event_id BIGINT,
    meas_event_field_concept_id INTEGER
);

CREATE INDEX IF NOT EXISTS measurement_person_idx ON omop.measurement(person_id);
CREATE INDEX IF NOT EXISTS measurement_event_idx ON omop.measurement(measurement_event_id);

CREATE TABLE IF NOT EXISTS omop.observation (
    observation_id BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    person_id BIGINT NOT NULL REFERENCES omop.person(person_id),
    observation_concept_id INTEGER NOT NULL REFERENCES omop.concept(concept_id),
    observation_date DATE NOT NULL,
    value_as_string TEXT
);
