# Spec: ECG-IR и расширение OMOP CDM (модуль `ecg-ir-omop-contract`)

Статус: архитектура утверждена пользователем 2026-12-17 с уточнениями; текст обновлён
Родительская карта: `docs/superpowers/specs/2026-12-17-harmonizer-capability-map.md`

## ASSUMPTIONS I'M MAKING

1. Стек сохраняется: C++20, MSVC 2022 x64, Qt 6.8.1, PostgreSQL **15+**, HDF5, Python/PyTorch.
2. OMOP CDM — клинический семантический слой; массив сигнала не хранится в OMOP. Сигнал лежит в HDF5, OMOP хранит ссылку и клинические понятия.
3. Каноническая версия — **OMOP CDM 5.5**; v5.4 — профиль совместимости. ECG-IR не зависит от версии OMOP; преобразование выполняется экспортным адаптером.
4. Собственные понятия — через Semantic Governance и локальный `elta_code`; стандартные OMOP `concept_id` не создаются и не подменяются.
5. SNOMED CT не поставляется в дистрибутиве: поддерживается импорт RF2-снимка пользователя с регистрацией версии/_release/лицензии. Кыргызстан не указан среди стран-участниц SNOMED International, поэтому бесплатное использование по правилам участников не предполагается; распространение содержимого требует лицензии через MLDS.
6. LLM/RAG/SLM не входят в первый релиз. Сопоставление детерминированное + ручное подтверждение.
7. Демоданные допустимы только в тестах и для проверки UI.

## 1. Objective

Создать контракт, по которому любая ЭКГ-запись из 23 разнородных наборов превращается в единое представление **ECG-IR** и далее в PostgreSQL (OMOP 5.5/5.4 + `elta.*`), HDF5 и экспорт (OMOP, HDF5, Parquet/CSV, PyTorch).

Успех: импорт воспроизводим и идемпотентен; исходная метка не теряется; разделены происхождение сигнала, его представление и история обработки; QC показывает пригодность под профиль задачи; путь от файла до стандартизированного понятия прослеживается.

## 2. Tech Stack

C++20/MSVC 2022 x64; Qt 6.8.1; PostgreSQL 15+; HDF5; Qt Test/CTest; Python 3.14; OMOP CDM 5.5 (канонический) и 5.4 (совместимость); DataQualityDashboard 2.9.0+ для проверки CDM 5.5; версионируемые снимки SNOMED RF2 (импорт по пути пользователя).

## 3. Commands

```
cmake --preset msvc-x64
cmake --build --preset msvc-x64-release
build/msvc-x64/elta_cardio_0.2/elta/Release/elta_tests.exe
```

Миграции: `migrations/001_omop_cdm55.sql`, `migrations/002_elta_extension.sql`, `migrations/003_omop_cdm54_compat.sql`.

## 4. Project Structure

```
docs/superpowers/specs/2026-12-17-*.md          — карта, контракт, план
src/core/domain/                                — ECG-IR типы
src/terminology/                                — словари, правила, governance
src/storage/postgres/migrations/                — SQL-миграции 5.5/5.4 + elta.*
src/storage/hdf5/                               — схема HDF5
resources/vocabularies/                         — только метаданные снимков, не содержимое SNOMED
tests/terminology/ tests/storage/               — контрактные тесты
```

## 5. Code Style

```cpp
struct SourceRecordRef {
    QUuid dataset_id;          // elta.ecg_dataset.dataset_id
    QString source_record_key; // как в источнике: "100", "00001"
    QByteArray source_sha256;
};
```

`snake_case` в SQL, `camelCase` в C++, `UPPER_SNAKE` для статусов. `NULL` вместо выдуманных значений. Каждая производная величина ссылается на `processing_run_id`.

## 6. Testing Strategy

Qt Test + CTest: контрактные тесты ECG-IR→SQL, ECG-IR→HDF5, идемпотентности, правил сопоставления, QC-профилей, обоих CDM-профилей (5.5 и 5.4). Интеграционные тесты на Chapman (CSV), PTB-XL (WFDB/multi-label/folds), MIT-BIH (WFDB/beat-level). Отдельный тест повторного импорта PTB-XL не должен создавать дубликаты.

## 7. Boundaries

- **Always:** сохранять исходный код метки; фиксировать `adapter_version`, `cdm_profile`, `mapping_version`, `sample_representation`; валидировать внешние данные на границе адаптера; параметризованный SQL; PostgreSQL 15+.
- **Ask first:** изменение схемы БД, новые OMOP-понятия, подключение LLM, включение чьего-либо словаря в дистрибутив.
- **Never:** писать сигнал в OMOP; превращать `UNKNOWN`/отсутствующую метку в `NEGATIVE`; zero-fill каналы; объединять пациентов из разных датасетов по совпадению признаков; ресемплировать при импорте; подменять неточным стандартным концептом.

## 8. ECG-IR — сущности и поля

### 8.1 ECGDataset
`dataset_id UUID PK`, `source_name TEXT NOT NULL`, `dataset_version TEXT`, `license TEXT`, `doi TEXT`, `source_url TEXT`, `downloaded_at TIMESTAMPTZ`, `adapter_id TEXT NOT NULL`, `adapter_version TEXT NOT NULL`, `cdm_profile TEXT NOT NULL DEFAULT '5.5' CHECK IN ('5.5','5.4')`, `checksum_manifest BYTEA`.

UNIQUE `(source_name, dataset_version, adapter_version)` `NULLS NOT DISTINCT`.

### 8.2 ECGSourceRecord — происхождение исходной записи
`source_record_id UUID PK`, `dataset_id UUID FK→ecg_dataset`, `source_record_key TEXT NOT NULL`, `subject_key TEXT NULL` (псевдоним), `source_sha256 BYTEA`, `source_representation TEXT NOT NULL CHECK IN ('NATIVE_DIGITAL','DIGITIZED_FROM_IMAGE','SYNTHETIC')`, `signal_present BOOLEAN NOT NULL`, `annotations_present BOOLEAN NOT NULL`.

Здесь **нет** `representation` операций обработки — они живут в `ECGSignal` и `ECGProcessingRun`. UNIQUE идемпотентности `(dataset_id, source_record_key, adapter_version) NULLS NOT DISTINCT`. Индексы по `dataset_id`, `source_sha256`, `subject_key`.

### 8.3 ECGSignal — конкретное представление сигнала
`signal_id UUID PK`, `source_record_id UUID FK`, `storage_uri TEXT NOT NULL`, `storage_format TEXT DEFAULT 'HDF5'`, `schema_version INT NOT NULL`, `channel_count INT NOT NULL`, `sample_count BIGINT NOT NULL`, `native_fs_hz DOUBLE PRECISION NULL`, `sample_representation TEXT NOT NULL CHECK IN ('RAW_DIGITAL_INT16','PHYSICAL_FLOAT32')`, `origin TEXT NOT NULL CHECK IN ('SOURCE','DERIVED','RECONSTRUCTED')`, `axis_order TEXT NOT NULL DEFAULT 'channel,sample'`, `import_fingerprint BYTEA NOT NULL`, `omop_procedure_occurrence_id BIGINT NULL`.

`native_fs_hz` допускает `NULL`: файл не теряется, но временные вычисления и ресемплинг блокируются. `omop_procedure_occurrence_id` — основная связь с OMOP; создаётся только если источник подтверждает процедуру, иначе `NULL`.

### 8.4 ECGChannel
`channel_id UUID PK`, `signal_id UUID FK`, `channel_index INT NOT NULL`, `source_name TEXT`, `canonical_lead TEXT`, `unit TEXT`, `gain DOUBLE PRECISION NULL`, `adc_zero DOUBLE PRECISION NULL`, `availability BOOLEAN NOT NULL DEFAULT TRUE`, `provenance_type TEXT NOT NULL CHECK IN ('MEASURED','DERIVED','RECONSTRUCTED')`.

UNIQUE `(signal_id, channel_index)`. Отсутствующий канал не создаётся нулевым.

### 8.5 ECGAnnotation / ECGEvent / ECGSegment / ECGDerivedFeature
Уровни: `RECORD | RHYTHM | BEAT | WAVEFORM | EVENT | QUALITY`.
Поля аннотации: `annotation_id UUID PK`, `source_record_id UUID FK`, `signal_id UUID FK NULL`, `annotation_level TEXT NOT NULL`, `source_code TEXT NOT NULL`, `source_system TEXT NOT NULL`, `sample_index BIGINT NULL`, `time_s DOUBLE PRECISION NULL`, `duration_s DOUBLE PRECISION NULL`, `lead TEXT NULL`, `mapping_status TEXT NOT NULL DEFAULT 'UNMAPPED'`, `target_standard_concept_id BIGINT NULL`, `method TEXT NULL`, `reviewer TEXT NULL`, `valid_from TIMESTAMPTZ NULL`.

`V` в MIT-BIH остаётся `BEAT`, а не диагнозом записи.

### 8.6 ECGProcessingRun — история обработки
`run_id UUID PK`, `input_signal_id UUID FK`, `output_signal_id UUID FK NULL`, `operation TEXT NOT NULL`, `parameters JSONB NOT NULL DEFAULT '{}'`, `adapter_version TEXT`, `algorithm_version TEXT NOT NULL`, `created_at TIMESTAMPTZ NOT NULL DEFAULT now()`.

Одна запись может иметь исходный сигнал и несколько производных: `SourceRecord → Signal A (native) / Signal B (resampled) / Signal C (filtered) / Signal D (derived lead)`.

### 8.7 ECGConceptMap — сопоставление и Semantic Governance
`map_id UUID PK`, `source_dataset TEXT`, `source_field TEXT`, `source_code TEXT`, `source_label TEXT`, `annotation_level TEXT`, `target_standard_concept_id BIGINT NULL`, `target_domain TEXT NULL`, `elta_code TEXT NULL` (например `ELTA-ECG-000001`), `mapping_status TEXT CHECK IN ('MAPPED','REVIEW','UNMAPPED','CONFLICT')`, `mapping_method TEXT CHECK IN ('MANUAL','RULE','LLM_ASSISTED')`, `mapping_version TEXT NOT NULL`, `approved_by TEXT NULL`, `valid_from TIMESTAMPTZ NULL`, `valid_to TIMESTAMPTZ NULL`, `rationale TEXT`.

Локальный термин ELTA — не стандартный OMOP concept; используется в `source_concept_id`-подобных полях и никогда не подменяет `target_standard_concept_id`. Новый термин проходит Semantic Governance и получает версию.

### 8.8 ECGProvenance
`provenance_id UUID PK`, `entity_type TEXT`, `entity_id UUID`, `source_uri TEXT`, `source_sha256 BYTEA`, `adapter_id TEXT`, `adapter_version TEXT`, `rule_version TEXT`, `cdm_profile TEXT`, `timestamp TIMESTAMPTZ`, `history JSONB`.

### 8.9 ECGDatasetSplit / ECGSplitMembership — воспроизводимость ML
`ecg_dataset_split(split_id UUID PK, dataset_id UUID FK, split_name TEXT, split_version TEXT, split_source TEXT, description TEXT, created_at TIMESTAMPTZ)`.
`ecg_split_membership(split_id UUID FK, source_record_id UUID FK, subject_key TEXT, fold_number INT, partition_name TEXT CHECK IN ('TRAIN','VALIDATION','TEST','USER'))`.

PTB-XL: `strat_fold` 1–8 TRAIN, 9 VALIDATION, 10 TEST; записи одного пациента — в одном фолде. Оригинальные значения не перезаписываются пользовательскими split; пользовательские split имеют `split_source='USER'`.

### 8.10 TerminologySnapshot (без содержимого SNOMED в поставке)
`snapshot_id UUID PK`, `vocabulary TEXT`, `edition TEXT`, `release_date DATE`, `rf2_path TEXT`, `license_info TEXT`, `sha256 BYTEA`, `registered_at TIMESTAMPTZ`.

При отсутствии снимка приложение работает с исходными кодами и локальными правилами, но не утверждает неподтверждённые соответствия.

## 9. OMOP CDM — отображение

| ECG-IR | OMOP | Правило |
|---|---|---|
| `ECGSourceRecord` с достоверным `subject_key` | `PERSON` (псевдонимизированный) | Не создавать PERSON без источника |
| диагноз `RECORD` | `CONDITION_OCCURRENCE` | Только явная метка |
| fs/длительность/HR/RR/QT/QRS | `MEASUREMENT` | `value_as_number`, `unit_concept_id`, `measurement_event_id`, `meas_event_field_concept_id` |
| неколичественные сведения | `OBSERVATION` | Статус метки, особенности набора |
| факт ЭКГ | `PROCEDURE_OCCURRENCE` | Только если источник подтверждает; иначе `omop_procedure_occurrence_id = NULL` |
| `VISIT_OCCURRENCE`, `DEVICE_EXPOSURE` | — | Только при реальных сведениях; не выдумывать |

Правильное имя поля OMOP: **`MEAS_EVENT_FIELD_CONCEPT_ID`** (не `EVENT_FIELD_CONCEPT_ID`). `MEASUREMENT_EVENT_ID` содержит `procedure_occurrence_id`; `MEAS_EVENT_FIELD_CONCEPT_ID` указывает, к какой таблице/полю относится ключ.

## 10. HDF5-контракт

```
/<record_key>.h5
  /signal/data                    [channels, samples]
  /signal/sample_representation   "RAW_DIGITAL_INT16" | "PHYSICAL_FLOAT32"
  /channels/lead_names, units, gain, adc_zero, availability
  /time/sampling_rate_hz          float64 или NULL-маркер
  /time/start_time, duration_seconds
  /annotations/beat|rhythm|waveform|quality
  /provenance/source_dataset, source_record_id, adapter_version,
              representation, processing_history
```

MVP: `PHYSICAL_FLOAT32` с обязательным сохранением исходных файлов и SHA-256. Если `PHYSICAL_FLOAT32`, gain применялся один раз при импорте и **не применяется повторно**. Если `RAW_DIGITAL_INT16`, калибровка выполняется при чтении. Ось записана в атрибуте `axis_order = "channel,sample"`.

При `native_fs_hz = NULL` QC возвращает `sampling_rate: {status: MISSING, severity: ERROR_FOR_TIME_ANALYSIS, action: REVIEW}`; сигнал сохраняется.

## 11. QC-профили

`RHYTHM_ANALYSIS`, `BEAT_CLASSIFICATION`, `MORPHOLOGY_ANALYSIS`, `TWELVE_LEAD_DIAGNOSIS`, `LONG_TERM_MONITORING`, `ALARM_DETECTION`, `ML_TRAINING`. Результат на профиль: `PASS`, `PASS_WITH_WARNINGS`, `NOT_SUITABLE`, `REVIEW`.

## 12. ETL и идемпотентность

Discovery → Detection → Extraction → Normalization (ECG-IR) → Semantic Mapping → QC → Transform → Load → Validation & Report.

`import_fingerprint = SHA256(dataset_id || source_record_key || adapter_version || source_bytes_sha256)`; загрузка `INSERT ... ON CONFLICT DO UPDATE`. Конфликтующий payload с тем же fingerprint → `CONFLICT`, не тихая замена.

## 13. Контракт адаптера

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

Ошибки: `{ code, message, details }`; коды `VALIDATION_ERROR`, `UNSUPPORTED_FORMAT`, `INCOMPLETE_GROUP`, `CONFLICT`, `IO_ERROR`.

## 14. Success Criteria

- ECG-IR покрывает клиническую запись, длительную запись, сокращение, эпизод, измерение.
- DDL проходит на чистой БД PostgreSQL 15+ и на миграции; описывает PK/FK/UNIQUE/CHECK/индексы 5.5 и 5.4.
- Повторный импорт PTB-XL не создаёт дубликатов.
- `V` в MIT-BIH остаётся BEAT-аннотацией; отсутствие метки даёт UNKNOWN/UNMAPPED.
- Разделены SourceRecord → Signal → ProcessingRun; несколько производных сигналов сосуществуют.
- HDF5 фиксирует `sample_representation`; PHYSICAL_FLOAT32 не калибруется повторно.
- Неизвестная частота сохраняет сигнал, но блокирует временной анализ.
- PTB-XL folds и пользовательские split сосуществуют без перезаписи.

## 15. Resolved decisions (бывшие open questions)

| Вопрос | Решение |
|---|---|
| Версия CDM | 5.5 каноническая, 5.4 совместимость; ECG-IR версионезависим; раздельные миграции и тесты; проверить DQD 2.9.0+ |
| Связь с процедурой | `elta.ecg_signal.omop_procedure_occurrence_id`; `MEASUREMENT_EVENT_ID` + `MEAS_EVENT_FIELD_CONCEPT_ID`; процедуру не выдумывать |
| Собственные концепты | Semantic Governance, `elta_code`, `target_standard_concept_id`, версия и `approved_by`; локальный термин — не стандартный OMOP concept |
| SNOMED CT | RF2-импорт по пути пользователя, регистрация edition/release/license; не включать в дистрибутив без лицензии (Кыргызстан не участник) |
| PTB-XL folds | `ecg_dataset_split` + `ecg_split_membership`; исходные и пользовательские split раздельно |
| Происхождение vs обработка | SourceRecord / Signal / ProcessingRun / Channel раздельно |
| HDF5 Representation | Явный `sample_representation`; MVP PHYSICAL_FLOAT32 + исходники и SHA-256 |
| Неизвестная fs | Импорт разрешён, временной анализ и ресемплинг заблокированы |
| PostgreSQL | 15+ (для `UNIQUE NULLS NOT DISTINCT`) |

## 16. Следующий шаг

Phase 2: `tasks/plan.md` — DDL-план, C++-контракт, HDF5-контракт, контрактные тесты. Код не пишется до утверждения плана.
