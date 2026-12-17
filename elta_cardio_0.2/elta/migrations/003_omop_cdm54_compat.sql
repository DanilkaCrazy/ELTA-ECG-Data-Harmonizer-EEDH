-- OMOP CDM 5.4 — профиль совместимости.
-- ECG-IR и elta.* не изменяются; экспортный адаптер выбирает профиль 5.4.
-- Структуры 5.4 сохранены в 5.5; разница фиксируется метаданными, а не второй моделью.

INSERT INTO omop.cdm_profile (profile_name, is_canonical, notes)
VALUES ('5.4', FALSE, 'Профиль совместимости: экспорт в структуры OMOP CDM 5.4')
ON CONFLICT (profile_name) DO UPDATE SET notes = EXCLUDED.notes;

COMMENT ON COLUMN elta.ecg_signal.omop_procedure_occurrence_id IS
    'Связь с omop.procedure_occurrence; NULL, если процедура не подтверждена источником';

COMMENT ON COLUMN elta.ecg_annotation.target_standard_concept_id IS
    'Стандартный OMOP/SNOMED concept_id; локальные термины хранятся в elta.ecg_concept_map.elta_code';
