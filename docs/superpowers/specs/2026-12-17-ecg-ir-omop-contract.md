# Spec: ECG-IR и расширение OMOP CDM (модуль `ecg-ir-omop-contract`)

Статус: черновик на утверждение · Дата: 2026-12-17
Родительская карта: `docs/superpowers/specs/2026-12-17-harmonizer-capability-map.md`

## ASSUMPTIONS I'M MAKING

1. Стек сохраняется: C++20, MSVC 2022 x64, Qt 6.8.1, PostgreSQL, HDF5, Python/PyTorch для специализированной обработки.
2. OMOP CDM — клинический семантический слой; **массив сигнала не хранится в OMOP**. Сигнал лежит в HDF5, OMOP хранит ссылку и клинические понятия.
3. Базовый профиль совместимости — OMOP CDM **v5.4** (по Reali et al., 2026); v5.5 — целевой экспортный профиль после проверки инструментов OHDSI. Версия CDM — явное поле конфигурации, а не константа в бизнес-логике.
4. Собственные понятия вводятся только через управляемый словарь расширений с версией; ближайший неточный стандартный термин не подменяет исходное понятие.
5. LLM/RAG/SLM не входят в первый релиз. Сопоставление детерминированное + ручное подтверждение.
6. Демоданные допустимы только в тестах и для проверки UI; исследовательские результаты строятся на реальных источниках.

→ Исправьте любое из этих допущений до утверждения спецификации.

## 1. Objective

Создать устойчивый контракт, по которому любая ЭКГ-запись из 23 разнородных наборов (Chapman–Shaoxing, PTB-XL, MIT-BIH Arrhythmia/AFDB/NSRDB/SVDB, INCART, QTDB, VTaC, VFDB, MIMIC-IV-ECG, ARGO и др.) превращается в единое внутреннее представление **ECG-IR** и далее в:

- PostgreSQL: OMOP CDM + контролируемое расширение `elta.*`;
- HDF5: многоканальные временные ряды с калибровкой и происхождением;
- экспорт: OMOP, HDF5, Parquet/CSV, PyTorch-тензоры.

Успех: один и тот же импорт воспроизводим (идемпотентен), исходная метка не теряется, тип сигнала и уровень аннотации сохраняются, QC показывает пригодность под профиль задачи, а путь от файла до стандартизированного понятия прослеживается.

## 2. Tech Stack

C++20 / MSVC 2022 x64; Qt 6.8.1 Widgets; PostgreSQL (OMOP CDM v5.4/v5.5 + schema `elta`); HDF5; GoogleTest/Qt Test через CMake/CTest; Python 3.14 для научных адаптеров; SNOMED CT и словари OMOP — версионируемые локальные снимки.

## 3. Commands

```
cmake --preset msvc-x64
cmake --build --preset msvc-x64-release
build/msvc-x64/elta_cardio_0.2/elta/Release/elta_tests.exe
```

Миграции (после реализации): `psql -f migrations/001_elta_ecg_extension.sql`, `psql -f migrations/002_omop_v54_core.sql`.

## 4. Project Structure

```
docs/superpowers/specs/2026-12-17-*.md     — карта и этот контракт
src/core/domain/                            — ECG-IR типы
src/terminology/mappings/                   — словари и правила
src/storage/postgres/migrations/            — SQL-миграции
src/storage/hdf5/                           — схема HDF5
resources/vocabularies/                     — снимки SNOMED/OMOP
tests/terminology/ tests/storage/           — контрактные тесты
```

## 5. Code Style

```cpp
// Все идентификаторы — UUID; исходный ключ хранится отдельно.
struct SourceRecordRef {
    QUuid dataset_id;          // elta.ecg_dataset.dataset_id
    QString source_record_key; // "100", "00001" — как в источнике
    QByteArray source_sha256;
};
```

Правила: `snake_case` для SQL, `camelCase` для C++, `UPPER_SNAKE` для статусов/перечислений; `NULL` вместо выдуманных значений; каждая производная величина ссылается на `processing_run_id`.

## 6. Testing Strategy

Qt Test + CTest: контрактные тесты ECG-IR→SQL, ECG-IR→HDF5, идемпотентности повторного импорта, правил сопоставления (`MAPPED/REVIEW/UNMAPPED/CONFLICT`), QC-профилей, версий CDM. Интеграционные тесты на трёх эталонных наборах: Chapman (CSV), PTB-XL (WFDB/multi-label), MIT-BIH (WFDB/beat-level). Тест повторного импорта PTB-XL обязан не создавать дубликаты.

## 7. Boundaries

- **Always:** сохранять исходный код/строку метки; фиксировать `adapter_version`, `cdm_version`, `mapping_version`; валидировать на границе адаптера; параметризованный SQL.
- **Ask first:** изменение схемы БД, добавление зависимостей, создание собственных OMOP-понятий, подключение LLM.
- **Never:** писать сигнал в OMOP; подменять `UNKNOWN`/отсутствующую метку на `NEGATIVE`; zero-fill отсутствующих каналов; автоматически объединять пациентов из разных датасетов; ресемплировать при импорте.

## 8. ECG-IR — сущности и поля

### 8.1 ECGDataset
`dataset_id UUID PK`, `source_name TEXT NOT NULL`, `dataset_version TEXT`, `license TEXT`, `doi TEXT`, `source_url TEXT`, `downloaded_at TIMESTAMPTZ`, `adapter_id TEXT NOT NULL`, `adapter_version TEXT NOT NULL`, `cdm_version TEXT NOT NULL DEFAULT '5.4'`, `checksum_manifest BYTEA`.

Уникальность: `(source_name, dataset_version, adapter_version)` — `UNIQUE NULLS NOT DISTINCT` (PG15+).

### 8.2 ECGSourceRecord
`source_record_id UUID PK`, `dataset_id UUID FK→ecg_dataset`, `source_record_key TEXT NOT NULL`, `subject_key TEXT NULL` (псевдоним; не реальный идентификатор пациента), `source_sha256 BYTEA`, `native_fs_hz DOUBLE PRECISION NULL`, `duration_s DOUBLE PRECISION NULL`, `signal_present BOOLEAN NOT NULL`, `annotations_present BOOLEAN NOT NULL`, `representation TEXT NOT NULL CHECK IN ('NATIVE_DIGITAL','DIGITIZED_FROM_IMAGE','RESAMPLED','FILTERED','DERIVED_LEAD','SYNTHETIC')`.

Уникальность идемпотентности: `(dataset_id, source_record_key, adapter_version)` `UNIQUE NULLS NOT DISTINCT`. Индекс по `dataset_id`, `source_sha256`, `subject_key`.

### 8.3 ECGSignal
`signal_id UUID PK`, `source_record_id UUID FK`, `storage_uri TEXT NOT NULL`, `storage_format TEXT DEFAULT 'HDF5'`, `schema_version INT NOT NULL`, `channel_count INT NOT NULL`, `sample_count BIGINT NOT NULL`, `native_fs_hz DOUBLE PRECISION NOT NULL`, `axis_order TEXT NOT NULL DEFAULT 'channel,sample'`, `import_fingerprint BYTEA NOT NULL`.

### 8.4 ECGChannel
`channel_id UUID PK`, `signal_id UUID FK`, `channel_index INT NOT NULL`, `source_name TEXT`, `canonical_lead TEXT`, `unit TEXT`, `gain DOUBLE PRECISION NULL`, `adc_zero DOUBLE PRECISION NULL`, `availability BOOLEAN NOT NULL DEFAULT TRUE`, `provenance_type TEXT CHECK IN ('MEASURED','DERIVED','RECONSTRUCTED')`.

Уникальность `(signal_id, channel_index)`. **Отсутствующий канал не создаётся как нулевой** — `availability=false`.

### 8.5 ECGAnnotation / ECGEvent / ECGSegment / ECGDerivedFeature / ECGProcessingRun
Единая таксономия уровней: `RECORD | RHYTHM | BEAT | WAVEFORM | EVENT | QUALITY`.
Поля аннотации: `annotation_id UUID PK`, `source_record_id UUID FK`, `signal_id UUID FK NULL`, `annotation_level TEXT NOT NULL`, `source_code TEXT NOT NULL`, `source_system TEXT NOT NULL`, `sample_index BIGINT NULL`, `time_s DOUBLE PRECISION NULL`, `duration_s DOUBLE PRECISION NULL`, `lead TEXT NULL`, `mapping_status TEXT NOT NULL DEFAULT 'UNMAPPED'`, `target_concept_id BIGINT NULL`, `method TEXT NULL`, `reviewer TEXT NULL`, `valid_from TIMESTAMPTZ NULL`.

`ECGProcessingRun`: `run_id UUID PK`, `input_signal_id UUID FK`, `output_signal_id UUID FK NULL`, `operation TEXT`, `parameters JSONB`, `adapter_version TEXT`, `algorithm_version TEXT`, `created_at TIMESTAMPTZ`.

### 8.6 ECGConceptMap
`map_id UUID PK`, `source_dataset TEXT`, `source_field TEXT`, `source_code TEXT`, `source_label TEXT`, `annotation_level TEXT`, `target_vocabulary TEXT`, `target_concept_id BIGINT NULL`, `target_domain TEXT NULL`, `mapping_status TEXT CHECK IN ('MAPPED','REVIEW','UNMAPPED','CONFLICT')`, `mapping_method TEXT CHECK IN ('MANUAL','RULE','LLM_ASSISTED')`, `mapping_version TEXT`, `reviewer TEXT`, `valid_from TIMESTAMPTZ`, `valid_to TIMESTAMPTZ NULL`, `rationale TEXT`.

Правило: сначала поиск стандартного концепта OMOP/SNOMED; только при отсутствии — управляемое расширение. Неточный «похожий» концепт не используется.

### 8.7 ECGProvenance
`provenance_id UUID PK`, `entity_type TEXT`, `entity_id UUID`, `source_uri TEXT`, `source_sha256 BYTEA`, `adapter_id TEXT`, `adapter_version TEXT`, `rule_version TEXT`, `cdm_version TEXT`, `timestamp TIMESTAMPTZ`, `history JSONB`.

## 9. OMOP CDM — отображение

| Сущность ECG-IR | OMOP таблица | Правило |
|---|---|---|
| `ECGSourceRecord` с достоверным `subject_key` | `PERSON` (псевдонимизированный) | Не создавать PERSON без источника |
| диагноз `RECORD` | `CONDITION_OCCURRENCE` | Только явная метка источника |
| частота/длительность/HR/RR/QT/QRS | `MEASUREMENT` | Значение + unit_concept_id + method |
| неколичественные сведения | `OBSERVATION` | Статус метки, особенности набора |
| факт выполнения ЭКГ | `PROCEDURE_OCCURRENCE` | Если источник подтверждает procedure |
| `VISIT_OCCURRENCE` | только при реальном визите | Не выдумывать визит для публичной записи |
| `DEVICE_EXPOSURE` | только при наличии сведений об устройстве | — |

Связь с сигналом: `MEASUREMENT.measurement_event_id` или отдельная колонка расширения `elta.ecg_signal.omop_procedure_id` — уточнить при реализации (Open Question №2).

## 10. HDF5-схема (фиксированный контракт)

```
/<record_key>.h5
  /signal/data              [channels, samples] float32
  /channels/lead_names      UTF-8 strings
  /channels/units           UTF-8 strings
  /channels/gain            float64[channels]
  /channels/adc_zero        float64[channels]
  /channels/availability    bool[channels]
  /time/sampling_rate_hz    float64
  /time/start_time          ISO-8601 string
  /time/duration_seconds    float64
  /annotations/beat|rhythm|waveform|quality
  /provenance/source_dataset, source_record_id, adapter_version,
              processing_history, representation
```

Порядок осей записан в атрибуте `axis_order = "channel,sample"`. Физическая калибровка: `physical_mV = (digital - adc_zero) / gain`; при неизвестном gain/units калибровка не выполняется.

## 11. QC-профили пригодности

`RHYTHM_ANALYSIS`, `BEAT_CLASSIFICATION`, `MORPHOLOGY_ANALYSIS`, `TWELVE_LEAD_DIAGNOSIS`, `LONG_TERM_MONITORING`, `ALARM_DETECTION`, `ML_TRAINING`. Результат — отдельная оценка на профиль (`PASS`, `PASS_WITH_WARNINGS`, `NOT_SUITABLE`, `REVIEW`), а не один общий «хорошо/плохо».

## 12. ETL-последовательность

1. Dataset Discovery → 2. Format Detection → 3. Extraction → 4. Internal Normalization (ECG-IR) → 5. Semantic Mapping → 6. QC → 7. Transform (OMOP + extension) → 8. Load (PostgreSQL + HDF5) → 9. Validation & Report.

Повторный импорт: `import_fingerprint = SHA256(dataset_id || source_record_key || adapter_version || source_bytes_sha256)`; загрузка через `INSERT ... ON CONFLICT DO UPDATE` с проверкой несовместимого payload → `CONFLICT`, а не тихая замена.

## 13. Commands / API boundary (контракт адаптера)

```cpp
class IECGDatasetAdapter {
public:
    virtual ~IECGDatasetAdapter() = default;
    virtual bool canOpen(const QString& source) const = 0;
    virtual DatasetDescriptor inspect(const QString& source, QString* error) = 0;
    virtual EcgIrRecord readRecord(const SourceRecordRef& ref, QString* error) = 0;
    virtual QVector<SourceAnnotation> readAnnotations(const SourceRecordRef& ref, QString* error) = 0;
    virtual QString adapterVersion() const = 0;
};
```

Ошибки: единая структура `{ code, message, details }`; коды `VALIDATION_ERROR`, `UNSUPPORTED_FORMAT`, `INCOMPLETE_GROUP`, `CONFLICT`, `IO_ERROR`. Внешние данные (WFDB/CSV/MAT/XML) считаются untrusted и валидируются на границе адаптера.

## 14. Success Criteria

- Контракт ECG-IR покрывает пять типов научных объектов: клиническая запись, длительная запись, сокращение, эпизод, измерение.
- SQL-DDL описывает все сущности §8 с PK/FK/UNIQUE/индексами и проходит на чистой БД и на миграции с существующей схемы.
- Тест повторного импорта PTB-XL не создаёт дубликатов.
- Для MIT-BIH `V` остаётся `BEAT`-аннотацией, а не диагнозом записи.
- Отсутствие метки даёт `UNKNOWN/UNMAPPED`, никогда `NEGATIVE`.
- HDF5-массив имеет форму `[channels, samples]` без искусственных нулевых каналов.

## 15. Open Questions

1. Утвердить v5.4 как базовый профиль и v5.5 как целевой?
2. Где хранить связь сигнала с OMOP `PROCEDURE_OCCURRENCE` — отдельным полем расширения или через `MEASUREMENT_EVENT_ID`?
3. Диапазон и правила выпуска собственных концептов расширения (>=2 000 000 000 по Reali et al.) — кто утверждает новые коды?
4. Версия/лицензия локального снимка SNOMED CT доступна ли легально для поставки?
5. Нужно ли в первом релизе хранить patient-level split/folds PTB-XL в расширении?

## 16. Следующий шаг (после утверждения)

Phase 2 `writing-plans`: план для `ecg-ir-omop-contract` (DDL-миграции, C++ типы ECG-IR, контрактный тест, HDF5-схема), затем задачи и реализация. Код в этой итерации **не пишется**.
