# Tasks: `ecg-ir-omop-contract`

Plan: `tasks/plan.md` · Spec: `docs/superpowers/specs/2026-12-17-ecg-ir-omop-contract.md`

## Phase 0 — Contract
- [x] Task 0: Update spec with 9 resolved decisions (commit pending in current turn)

## Phase 1 — SQL foundation
- [x] Task 1: DDL core signal entities (PG15+, 5.5 profile)
- [x] Task 2: DDL semantics, splits and 5.4 compatibility profile

### Checkpoint: SQL foundation
- [x] Migrations present and verified by contract tests (static DDL assertions)
- [ ] Real `psql` apply on clean PG15+ — blocked: PostgreSQL not installed in environment
- [ ] Human review before C++ types

## Phase 2 — C++ contract
- [x] Task 3: ECG-IR domain types
- [x] Task 4: Adapter and error contract

### Checkpoint: C++ contract
- [x] Types compile, tests pass, no dataset adapter implementations yet

## Phase 3 — HDF5
- [x] Task 5: HDF5 schema writer/reader (C++ descriptor + h5py writer; реальный .h5 проверен)

## Phase 4 — Tests and export
- [x] Task 6: Fixture-based contract tests (PTB-XL, Chapman, MIT-BIH, idempotency, unknown fs)
- [x] Task 7: OMOP export adapters 5.5 and 5.4

### Checkpoint: Complete
- [x] Spec §14 success criteria verified by contract tests
- [x] Full suite green: 21 suites, 0 failures
- [x] DDL applied statically (real `psql` run blocked: PostgreSQL not installed)
- [x] Human review: архитектура принята, но полный переход к format-adapters условный

## Checkpoint: MIT-BIH WFDB ingestion vertical slice (2026-12-17)
- [x] Реальный фрагмент MIT-BIH record 100 из `build/msvc-x64/data/mitbih/...` (10 с, 3600 отсчётов)
- [x] WFDBAdapter через официальную библиотеку `wfdb` 5.0.0 (inspect / readSignalBlock / readAnnotations)
- [x] Явное преобразование осей [samples, channels] → [channels, samples]
- [x] ECG-IR: каналы MLII/V5, fs 360, gain 200, BEAT-аннотации, fingerprint
- [x] HDF5 round-trip реальных значений MIT-BIH
- [x] Регрессия: 22 набора тестов, 0 failures
- [x] PostgreSQL-сохранение метаданных MIT-BIH: 1 dataset, 1 source record, 1 signal, 2 channels, 14 annotations, 1 provenance
- [x] Транзакционность через psycopg `with connect()`; идемпотентность по import_fingerprint + детерминированные ID аннотаций/provenance
- [x] Интеграционный тест против реальной PostgreSQL 15 (локальный кластер, env PG*)

## Этап 3 — ECG Workstation 2.0: фундамент (2026-12-28)
- [x] Корректный антиалиасинг в `resampler.cpp`: windowed-sinc FIR (окно Ханна) перед интерполяцией; тест подавления тона 180 Гц при понижении 500→250 Гц (>20 дБ) и сохранения полосы 10 Гц
- [x] `python/derived_signal.py`: производный сигнал + `ecg_processing_run` + `ecg_channel` + `ecg_provenance` в одной транзакции PostgreSQL; неизменяемость исходного сигнала
- [x] `DerivedSignalService`: оконное чтение → ресемплинг → атомарная публикация HDF5 с проверкой SHA → регистрация + журнал публикации; идемпотентность
- [x] `SignalProcessingPage` в интегрированном режиме асинхронно создаёт производный сигнал через QtConcurrent и обновляет каталог
- [x] Оконное чтение в рабочей станции: `EcgRecord::windowOffsetSamples/totalSamples`, `TrackView` с 12 отведениями и независимыми масштабами, подгрузка видимого окна при прокрутке/зуме (debounce 120 мс)
- [x] Реальный QC: `real_qc_engine.{h,cpp}` ((fs, число отведений, длительность, NaN, flatline, насыщение, пропуски, мин. СКО), `QcService` по окнам из HDF5, подключён к `QcDashboard` вместо `nullptr`
- [x] Регрессия: 26 наборов тестов, 0 failures

## Этап 2.2 — Reliability & Data Integrity (2026-12-26)
- [x] `ImportPage`: устранён захват `finishedConn` по ссылке на локальную переменную; ограниченное завершение `QThread` в деструкторе
- [x] Устранена гонка отмены: сброс флага до запуска потока (`resetCancel()`), проверки отмены на этапах подготовки, чтения, публикации и регистрации
- [x] `ImportService`: явная проверка обязательного `out` + тест null output / cancel before start
- [x] `migrations/006_import_publication_journal.sql` + `python/import_journal.py`: журнал `PREPARING→VERIFIED→PUBLISHED→REGISTERED/FAILED/RECOVERY_REQUIRED`, регистрация в той же транзакции что и `ecg_signal`, команда `recover` для восстановления после аварии
- [x] Атомарность HDF5 усилена: уникальные `.tmp.<uuid>.h5`, `QLockFile`, проверка содержимого по SHA-256 (обнаружение «та же форма — другое содержимое»)
- [x] Оконное чтение: порт `ISignalStorage` + `Hdf5SignalStorage` + `workspace_catalog.py block` (только выбранные каналы и диапазон отсчётов, без загрузки whole array)
- [x] Диагностика: валидация каталога JSON, `Disconnected` при недоступном PostgreSQL, отдельный счётчик отсутствующих HDF5, устойчивый `source_record_id` + версия датасета в подсчёте уникальных записей, контролируемый словарь representation
- [x] Регрессия: 26 наборов тестов, 0 failures

## Этап 2.1 — GUI Integration Hardening (2026-12-26)
- [x] Асинхронный импорт: `ImportWorker`/`QThread`, queued-прогресс, отмена (`ImportService::cancel`), защита от повторного запуска, корректное завершение потока при закрытии страницы
- [x] Атомарная публикация HDF5: `publishHdf5Atomically` (tmp → `hdf5_verify.py` → rename), проверка существующего файла, восстановление после повреждения/обрыва, откат файла при ошибке PostgreSQL
- [x] Идентичность сигнала независимо от аннотаций: миграция `005_signal_representation.sql` (`ecg_signal.representation` + backfill из payload), `EcgSignal::representation`, `workspace_catalog.py` без подзапроса к аннотациям
- [x] Раздельные KPI: `DatasetInfo::recordCount` (уникальные ЭКГ) и `signalCount` (представления); главная показывает обе колонки
- [x] Выбор представления PTB-XL в GUI: 500 Гц (hr) / 100 Гц (lr) / оба; `ImportRequest::variants` и смешанный импорт в `ImportService`; `wfdb_adapter.py` обрезает `sampto` до `sig_len`
- [x] Состояния рабочего пространства `Connected/Disconnected/Empty/Error`: `WorkspaceRepository::checkStatus()`, различение пустого каталога и ошибки БД, автоматический откат в демо при недоступном контуре на старте, отображение ошибки в главной и statusBar
- [x] Регрессия: 26 наборов тестов, 0 failures (включая отмену импорта, повреждённый HDF5, повторный импорт, hr+lr, недоступную БД, миграцию 005)

## Этап 2 — GUI architecture / подключение к реальному контуру (2026-12-25)
- [x] `ports/ports.h`: `RecordSummary`, `DatasetInfo`, `ImportRequest`, `ImportOutcome`, `IImportService`; `IRecordRepository::summaries/datasets/loadSignal` (без загрузки всех массивов в память)
- [x] `adapters/postgres/real_record_repository.{h,cpp}` + `python/workspace_catalog.py`: каталог из `elta.*`, сигналы из HDF5, удаление из БД, фильтр по датасету
- [x] `app/import_service.{h,cpp}`: единый контур адаптер → ECG-IR → HDF5 → PostgreSQL, прогресс и ошибки по записям; `writeSignalToHdf5` вынесен в `storage/hdf5/hdf5_contract`
- [x] `app/workspace_repository.{h,cpp}`: прокси между `DemoRecordRepository` и `RealRecordRepository`, переключение в верхней панели без пересоздания страниц
- [x] `MainWindow`: режим «Демо-данные / Реальные данные» с probe PostgreSQL/HDF5 и откатом при недоступности
- [x] `HomePage`: реальные KPI из каталога, удалены фиктивные 8420/2840/1220 и `D:\Datasets\`
- [x] `ImportPage`: в интегрированном режиме «Импортировать выбранные» вызывает `IImportService` и обновляет страницы
- [x] `WorkstationPage`/`Workstation`: пул по `summaries()`, загрузка сигнала через `loadSignal`, восстановление сессии из реального репозитория
- [x] `SignalProcessingPage`: русский заголовок, `m_skip` и выбор отведений учитываются при ресемплинге, источник из `loadSignal`
- [x] Регрессия: 26 наборов тестов, 0 failures (включая `WorkspaceServiceTest` и GUI-тест переключения режимов)

## Этап 1 — Стабилизация данных (2026-12-24)
- [x] `migrations/004_ecg_annotation_and_split_evolution.sql`: идемпотентный апгрейд существующей БД (source_payload JSONB, CHECK с UNKNOWN по фактическому имени ограничения, снятие legacy UNIQUE (split_id, subject_key), триггер fold)
- [x] `python/test_migration_upgrade.py`: тест перехода от схемы до 0a6c470 → 004 → 002 в изолированной temporary-схеме; подключён к `elta_tests.exe` и CI `migrations.yml`
- [x] `elta_persistence.py`: сравнение `source_sha256` при ON CONFLICT, явная ошибка `SOURCE_CONTENT_CHANGED` (транзакция откатывается)
- [x] `PtbxlSession` + `serve` в `ptbxl_csv_reader.py`: один процесс на датасет, индекс CSV и кеш SHA; 40 записей × 2 представления ~0.22 с на метаданные/манифесты
- [x] `source_sha256` PTB-XL = хеш полного манифеста ЭКГ (hr+lr+CSV), `import_fingerprint` различает 100/500 Гц
- [x] RECORD-аннотации PTB-XL и Chapman: `sampleIndex`/`startSample` = nullopt
- [x] Массовый тест: 40 записей hr+lr, 20 реальных HDF5/PostgreSQL импортов, инварианты patient/fold, fingerprint, idempotency, существование URI
- [x] Регрессия: 25 наборов тестов, 0 failures

## Checkpoint: PTB-XL 1.0.3 (2026-12-24)
- [x] PtbxlMetadataReader (CSV validation: 21 799 записей, 0 дублей ecg_id; scp_codes; scp_statements)
- [x] PtbxlAdapter: WFDB hr/lr + CSV, source_record_key = ecg_id, subject_key = patient_id
- [x] SCP-коды: RECORD-аннотации, source_value, статус UNKNOWN при 0 и UNMAPPED для положительных; diagnostic_class/subclass/category в source_payload
- [x] Split persistence: исходный strat_fold 1–10, TRAIN/VALIDATION/TEST, несколько записей одного пациента в одном fold разрешены (триггер согласованности)
- [x] 500 Hz и 100 Hz — самостоятельные представления с разными fingerprint
- [x] PostgreSQL: 2 записи пациента 11031, fold 8, 12 каналов каждая; UNKNOWN/UNMAPPED статусы
- [x] Коррекция: детерминированный signal_id по fingerprint (нет дублей provenance при свежем повторном импорте), subject_key из membership, adapter_id из версии адаптера, clean() удаляет split-записи, sampleCount из реального блока
- [x] HDF5 round-trip реальной `00001_hr`: 12 отведений I..V6, mV, gain 1000, fs 500, 5000 отсчётов
- [x] Регрессия: 25 наборов тестов, 0 failures

## Checkpoint: Chapman WFDB (PhysioNet 1.0.0) (2026-12-18)
- [x] Выбран полный PhysioNet-релиз 1.0.0 (45 152 записей) — расширяем WFDBAdapter, а не CSVAdapter
- [x] Реальная запись JS00001: .hea/.mat, fs 500, 12 отведений I..V6, gain 1000/mV
- [x] Диагностические коды из #Dx: в заголовке сохраняются как RECORD annotations (Chapman-SNOMED-CT), UNMAPPED до проверки
- [x] Отсутствующий .atr не создаёт beat-аннотации
- [x] HDF5 round-trip 60 000 отсчётов; PostgreSQL: 1 signal, 12 channels, 3 annotations, 1 provenance
- [x] Регрессия: 24 набора тестов, 0 failures

## Checkpoint: Level C hardening (2026-12-18)
- [x] SHA-256 реальных исходных файлов .hea/.dat/.atr + manifest_sha256 вместо псевдохеша
- [x] import_fingerprint = SHA256(dataset || record || adapter || manifest), конфликт storage_uri при том же fingerprint
- [x] Классификация '+' и '(AFIB' как RHYTHM; BEAT-символы отдельно
- [x] sample_index абсолютный + start_sample; UUIDv5 аннотации по полному естественному ключу
- [x] verify аннотаций/fingerprint; проверка существования HDF5 по storage_uri
- [x] FK на omop_procedure_occurrence_id и тест rollback; два фрагмента и изменённый источник
- [x] Документация local postgres: scram-sha-256 вместо trust

## Checkpoint: Contract Hardening (2026-12-17)

Issue draft: `docs/reviews/2026-12-17-contract-hardening-issue.md`
- [x] HDF5 writer принимает и записывает реальные массивы сигнала
- [x] Добавлен HDF5 reader и round-trip тест
- [x] Исправлено поле start_time и временная семантика
- [x] Официальные DDL OHDSI используются как основа OMOP 5.5/5.4 (подстановка @cdmDatabaseSchema → public через scripts/prepare_cdm_sql.py)
- [x] Минимальная схема переименована в OMOP_MINIMAL_TEST_PROFILE (fixture)
- [x] OMOP exporter разделён по доменам; параметры привязаны к оператору; проверка domain_id по словарю; профиль 5.4 влияет на SQL
- [x] Удалены CURRENT_DATE, 0, фиктивные person_id и некорректные плейсхолдеры
- [ ] Добавлены реальные fixtures WFDB, CSV и PTB-XL — пока контрактные фикстуры
- [x] Проверяется повторный импорт и уникальность fingerprint
- [x] CI-прогон с PostgreSQL 15 — SUCCESS на коммите 7729663 (generate → 001/003 → 002); локально psql недоступен
- [x] HDF5 writer читает исходный файл блоками (BLOCK_SAMPLES), не загружая весь сигнал в память
