# Implementation Plan: `ecg-ir-omop-contract` (ELTA ECG Harmonizer)

> **For agentic workers:** REQUIRED SUB-SKILL: Use `superpowers:executing-plans` for inline execution or `superpowers:subagent-driven-development`. Steps are tracked in `tasks/todo.md`.

**Goal:** Implement the approved ECG-IR ↔ OMOP CDM 5.5/5.4 ↔ HDF5 contract: SQL schema, C++ domain types, HDF5 layout and contract tests, before any dataset adapters are written.

**Architecture:** One version-independent ECG-IR; OMOP stays clinical semantics; arrays live in HDF5; `elta.*` holds ECG-specific structure and provenance. PostgreSQL 15+. `SourceRecord → Signal → ProcessingRun` is the core separation.

**Spec:** `docs/superpowers/specs/2026-12-17-ecg-ir-omop-contract.md`
**Capability map:** `docs/superpowers/specs/2026-12-17-harmonizer-capability-map.md`

## Overview

Phase 2 plan for the first module of the harmonizer. No dataset adapters, GUI, or ETL orchestration yet. Each task leaves the repository buildable and testable.

## Architecture Decisions

- OMOP CDM 5.5 canonical, 5.4 compatibility; separate migrations and tests; one internal model.
- `elta.ecg_signal.omop_procedure_occurrence_id` is the primary signal↔procedure link; OMOP `MEASUREMENT_EVENT_ID` + `MEAS_EVENT_FIELD_CONCEPT_ID` link measurements to a procedure.
- Custom ELTA concepts are governed by Semantic Governance and stored via `elta_code`, never as fabricated standard `concept_id`.
- SNOMED CT RF2 is imported by the user; the dictionary content is not bundled.
- HDF5 stores `sample_representation` explicitly; MVP uses `PHYSICAL_FLOAT32` with untouched originals and SHA-256.
- `native_fs_hz` is nullable; signal is kept, time analysis blocked.
- PostgreSQL 15+ for `UNIQUE NULLS NOT DISTINCT`.

## Task List

### Phase 0: Contract update (COMPLETE, 2026-12-17)
- [x] Task 0: Update spec with all 9 resolved decisions — verified: `docs/superpowers/specs/2026-12-17-ecg-ir-omop-contract.md` §15.

### Phase 1: SQL foundation
- [ ] Task 1: DDL for core signal entities
  - **Description:** `migrations/001_omop_cdm55.sql` + `migrations/002_elta_extension.sql`: `ecg_dataset`, `ecg_source_record`, `ecg_signal`, `ecg_channel`, `ecg_processing_run`. PostgreSQL 15+ types, PK/FK/UNIQUE `NULLS NOT DISTINCT`, CHECK constraints, indexes on FK/sha256/subject_key.
  - **Acceptance:** clean PG15 applies migrations; `native_fs_hz` nullable; `sample_representation` CHECK; `omop_procedure_occurrence_id BIGINT NULL`; idempotency UNIQUE present.
  - **Verification:** `psql -f migrations/001_omop_cdm55.sql && psql -f migrations/002_elta_extension.sql`; contract test asserts schema via information_schema.
  - **Dependencies:** Task 0
  - **Files:** `migrations/001_omop_cdm55.sql`, `migrations/002_elta_extension.sql`, `tests/storage/test_schema.cpp`
  - **Scope:** M

- [ ] Task 2: DDL for semantics, splits and compatibility profile
  - **Description:** `ecg_annotation`, `ecg_event`, `ecg_segment`, `ecg_derived_feature`, `ecg_concept_map`, `ecg_provenance`, `ecg_dataset_split`, `ecg_split_membership`, `terminology_snapshot`; plus `migrations/003_omop_cdm54_compat.sql`.
  - **Acceptance:** annotation levels CHECK; `target_standard_concept_id` and `elta_code` separated; folds 1–10 and `partition_name` CHECK; original split not overwritten; 5.4 profile migrates independently.
  - **Verification:** migration applies; contract test inserts PTB-XL-like split rows and enforces uniqueness.
  - **Dependencies:** Task 1
  - **Files:** `migrations/002_elta_extension.sql`, `migrations/003_omop_cdm54_compat.sql`, `tests/storage/test_semantics.cpp`
  - **Scope:** M

### Checkpoint: SQL foundation
- [ ] Both migrations apply on clean PostgreSQL 15+ and on an existing schema.
- [ ] Tests pass; review with human before moving to C++ types.

### Phase 2: C++ domain contract
- [ ] Task 3: ECG-IR domain types
  - **Description:** `EcgIrRecord`, `EcgSignal`, `EcgChannel`, `EcgAnnotation`, `EcgEvent`, `EcgSegment`, `EcgDerivedFeature`, `EcgProcessingRun`, `DatasetSplit`, `SourceRecordRef`, `TerminologySnapshot` in `src/core/domain/`.
  - **Acceptance:** fields mirror spec §8; nullable fs represented as `std::optional<double>`/NaN contract; `sample_representation` enum; several derived signals per record possible.
  - **Verification:** `elta_tests.exe` type/contract tests pass; build succeeds.
  - **Dependencies:** Task 1
  - **Files:** `src/core/domain/*.h/.cpp`, `tests/domain/test_ecg_ir.cpp`, CMakeLists
  - **Scope:** M

- [ ] Task 4: Adapter and error contract
  - **Description:** `IECGDatasetAdapter` with `canOpen/inspect/readRecord/readAnnotations/adapterVersion`; structured `{code,message,details}` errors.
  - **Acceptance:** interface compiles; fake adapter used in tests; boundary validation demonstrated.
  - **Verification:** focused Qt Test for error semantics.
  - **Dependencies:** Task 3
  - **Files:** `src/core/application/IECGDatasetAdapter.h`, `tests/domain/test_adapter_contract.cpp`
  - **Scope:** S

### Checkpoint: C++ contract
- [ ] All domain types compile and tests pass; no adapter implementations yet.

### Phase 3: HDF5 contract
- [ ] Task 5: HDF5 schema writer/reader
  - **Description:** groups/attributes per spec §10; explicit `sample_representation`, `axis_order`, calibration arrays, annotations, provenance.
  - **Acceptance:** roundtrip preserves shape `[channels, samples]`, units, gain, fs, representation and provenance; PHYSICAL_FLOAT32 is never recalibrated; NULL fs marker preserved.
  - **Verification:** `tests/storage/test_hdf5_contract.cpp` passes.
  - **Dependencies:** Task 3
  - **Files:** `src/storage/hdf5/*`, `tests/storage/test_hdf5_contract.cpp`, CMakeLists
  - **Scope:** M

### Phase 4: Contract tests and OMOP export
- [ ] Task 6: Fixture-based contract tests
  - **Description:** synthetic fixtures for PTB-XL (CSV/WFDB-like multi-label + folds), Chapman (CSV labels), MIT-BIH (beat-level `V`), duplicated import, unknown fs, unmapped label.
  - **Acceptance:** PTB-XL re-import idempotent; `V` stays BEAT; missing label stays UNKNOWN/UNMAPPED; unknown fs keeps signal but blocks time analysis.
  - **Verification:** full `elta_tests.exe` green.
  - **Dependencies:** Tasks 2–5
  - **Files:** `tests/integration/fixtures/*`, `tests/integration/test_contract.cpp`, CMakeLists
  - **Scope:** M

- [ ] Task 7: OMOP export adapters 5.5 and 5.4
  - **Description:** export ECG-IR into OMOP tables with `MEASUREMENT_EVENT_ID` / `MEAS_EVENT_FIELD_CONCEPT_ID`; profile selection; no fabricated VISIT/PROCEDURE.
  - **Acceptance:** both profiles produce valid rows; DataQualityDashboard-compatible structure for 5.5; procedure link respects `omop_procedure_occurrence_id = NULL`.
  - **Verification:** SQL-level tests for both profiles; build and full suite.
  - **Dependencies:** Tasks 1–6
  - **Files:** `src/storage/postgres/omop_export_*`, `tests/storage/test_omop_export.cpp`, CMakeLists
  - **Scope:** M

### Checkpoint: Complete contract module
- [ ] All acceptance criteria from spec §14 verified.
- [ ] Full suite green on both CDM profiles.
- [ ] Human review before starting `format-adapters`.

## Risks and Mitigations

| Risk | Impact | Mitigation |
|---|---|---|
| OMOP 5.4/5.5 divergence leaks into ECG-IR | High | One internal model; export adapters; separate tests |
| Custom concepts become fake standards | High | `elta_code` + governance; `target_standard_concept_id` only from real dictionaries |
| SNOMED licensing in KG country | High | RF2 import by user; no bundled content; license metadata |
| Unknown fs loses signal | High | Nullable fs + QC block, not reject |
| Re-import duplicates | High | `import_fingerprint` + UNIQUE + ON CONFLICT |
| PostgreSQL <15 | Medium | Fix 15+ in spec, no silent fallback |

## Open Questions

None blocking after user's 2026-12-17 decisions. Non-blocking check: confirm concrete OHDSI tools used for validation beyond DataQualityDashboard 2.9.0.

## Execution rulings (2026-12-17)

- **Ruling:** PostgreSQL не установлен в окружении → DDL проверяется статическими контрактными тестами (наличие таблиц/колонок/ограничений), реальный `psql`-прогон отложен. Стоимость при ошибке: синтаксическую ошибку DDL тест не поймает.
- **Ruling:** HDF5 C++ SDK отсутствует → HDF5-контракт реализован как C++-дескриптор + Python/`h5py`-писатель; реальный `.h5` проверен (группы, форма `[2,100]`, атрибуты). Стоимость при ошибке: для записи сигнала приложению нужен Python с `h5py`.
- **Ruling:** поле `signals` в `EcgIrRecord` переименовано в `signalList`: Qt-макрос `signals` раскрывается в `public` и ломает объявление. Стоимость при ошибке — несовместимость имени с ранним черновиком.
- **Ruling:** helpers `toString` переименованы в `toDbString`: конфликтовали с `QTest::toString` через ADL. Стоимость при ошибке — только имя публичной функции.
- **Ruling:** фикстуры Task 6 — контрактные (проверяют типы/правила), а не реальные парсеры датасетов; реальные адаптеры — следующий модуль `format-adapters`. Стоимость при ошибке: синтаксис WFDB/CSV ещё не проверен на реальных файлах.
- **Ruling:** `UNIQUE (vocabulary_id)` для OMOP 5.4 — локальное дополнение профиля ELTA, а не часть официального DDL OHDSI. Официальные шаблоны остаются неизменными в `vendor/ohdsi/`; дополнение генерируется в `migrations/generated/5.4/elta_vocabulary_unique.sql`. Оформлено через `DO $$ ... IF NOT EXISTS ... $$`, поэтому повторный запуск миграции идемпотентен. Стоимость при ошибке: если OHDSI добавит это ограничение в официальный DDL, локальный DO-блок просто не сработает (конфликта не будет).
