# Capability Map: ELTA ECG Harmonizer (EEDH)

Статус: черновик на утверждение · Дата: 2026-12-17

| Module id | Ответственность | Зависимости |
|---|---|---|
| `ecg-ir-omop-contract` | ECG-IR, OMOP CDM v5.4/v5.5 и контролируемое расширение `elta.*`: сущности, поля, ключи, статусы, правила преобразования | — |
| `format-adapters` | WFDB, CSV, MAT, EDF, DICOM Waveform, XML; единый интерфейс adapter → ECG-IR | `ecg-ir-omop-contract` |
| `harmonization` | Единицы, отведения, калибровка, частота, происхождение сигнала | `ecg-ir-omop-contract` |
| `terminology` | Словари SNOMED CT / OMOP, ручное сопоставление, версии правил, `UNMAPPED`/`REVIEW`/`CONFLICT` | `ecg-ir-omop-contract` |
| `qc-engine` | File / Header / Calibration / Unit / Lead / Signal / Duration / Annotation / Label / Duplicate / Provenance + профили пригодности | `ecg-ir-omop-contract`, `harmonization` |
| `storage` | PostgreSQL (OMOP + расширение) и HDF5 (массивы); атомарная запись, идемпотентность | `ecg-ir-omop-contract` |
| `etl-orchestration` | Extraction → Transform → Load → Validation & Report; фоновые задачи, отчёт | `format-adapters`, `harmonization`, `terminology`, `qc-engine`, `storage` |
| `harmonizer-gui` | Dataset Manager, Import Wizard, Concept Mapping Studio, QC & Import Report, OMOP Export | `etl-orchestration` |

Порядок сборки: `ecg-ir-omop-contract` → `format-adapters` + `harmonization` + `terminology` → `qc-engine` + `storage` → `etl-orchestration` → `harmonizer-gui`.

Принцип: `harmonizer-gui` — самостоятельный инструмент, который может собираться и работать без ECG Workstation; оба продукта разделяют доменные контракты и heterogeneous-слой, но не экраны.

Первый модуль для спецификации: `ecg-ir-omop-contract` — выбран пользователем как следующий практический шаг.
