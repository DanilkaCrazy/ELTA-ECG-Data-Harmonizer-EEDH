# GitHub issue draft: contract-hardening перед format-adapters

> Авторизованного `gh`/токена в окружении нет, поэтому задача сохранена как файл и готова к публикации.

**Title:** Contract hardening: HDF5 samples, official OMOP DDL, domain-aware export, real fixtures

**Labels:** `contract-hardening`, `blocked:format-adapters`

## Body

Решение по checkpoint `ecg-ir-omop-contract`: архитектурный контракт ECG-IR / OMOP / HDF5 принимается как основа дальнейшей разработки. Коммит `db70a2b` зафиксирован как завершение первоначального этапа реализации контракта.

Перед полноценной реализацией `format-adapters` необходимо выполнить этап `contract-hardening`.

### Обязательные исправления

1. **HDF5**
   - [x] Запись реального массива отсчётов, а не нулевого заполнения; проверка формы `[channels, samples]`.
   - [x] Чтение HDF5 и round-trip тест с численным сравнением.
   - [x] Исправлена семантика `time/start_time`: отдельно от `provenance.representation`.
   - [ ] Блочная запись больших сигналов (chunked dataset — сделано; явное секционирование по блокам — остаётся).

2. **OMOP**
   - [x] Официальные DDL OHDSI 5.5 и 5.4 как основа, урезанная схема перенесена в `OMOP_MINIMAL_TEST_PROFILE`.
   - [x] Экспорт разделён по доменам: Measurement / Condition / Observation; ECG-аннотации не пишутся в MEASUREMENT.
   - [x] Удалены `CURRENT_DATE`, фиктивные `person_id`, `0` и некорректные плейсхолдеры; используются параметризованные значения.
   - [ ] Проверка домена `measurement_concept_id` по локальному снимку словаря.

3. **База данных**
   - [ ] Реальное применение миграций в PostgreSQL 15+ (CI- workflow добавлен, локально psql недоступен).
   - [x] UNIQUE для `import_fingerprint`, CHECK индекса канала, UNIQUE (`split_id`, `subject_key`), привязка mapping к `snapshot_id`.

4. **Интеграционные тесты**
   - [ ] Небольшие реальные фрагменты MIT-BIH, Chapman, PTB-XL (пока контрактные фикстуры).
   - [x] HDF5 round-trip, повторный импорт, метки V/BEAT, неизвестная частота.

### После выполнения

Перейти к `format-adapters` в порядке: WFDBAdapter (MIT-BIH) → CSVAdapter (Chapman) → PTBXLAdapter (WFDB + CSV + patient-level folds). Каждый адаптер должен проходить интеграционный тест от исходного файла до ECG-IR, HDF5 и сохранённых метаданных.

Не начинать полноценный ETL для всех наборов до прохождения критериев.
