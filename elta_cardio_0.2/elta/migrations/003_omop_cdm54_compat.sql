-- OMOP CDM 5.4 — профиль совместимости на официальных DDL OHDSI.
\ir ../vendor/ohdsi/5.4/postgresql/OMOPCDM_postgresql_5.4_ddl.sql
\ir ../vendor/ohdsi/5.4/postgresql/OMOPCDM_postgresql_5.4_primary_keys.sql
\ir ../vendor/ohdsi/5.4/postgresql/OMOPCDM_postgresql_5.4_indices.sql
\ir ../vendor/ohdsi/5.4/postgresql/OMOPCDM_postgresql_5.4_constraints.sql

COMMENT ON COLUMN elta.ecg_signal.omop_procedure_occurrence_id IS
    'Ссылка на procedure_occurrence от официальной схемы OMOP; NULL если процедура не подтверждена';
COMMENT ON COLUMN elta.ecg_annotation.target_standard_concept_id IS
    'Стандартный concept_id; локальные термины — в elta.ecg_concept_map.elta_code';
