# ELTA Data Studio (EEDH)

Настольная исследовательская среда для унификации, каталогизации, просмотра, контроля качества и подготовки ЭКГ-данных к экспериментам с моделями. Репозиторий `ELTA-ECG-Data-Harmonizer-EEDH`, продукт — **ELTA Data Studio**. Это не клиническая диагностическая система.

## Структура репозитория (объединённые задачи)

| Папка | Назначение |
| --- | --- |
| `elta_cardio_0.2/elta/` | Приложение ELTA Data Studio: C++20/Qt 6.8.1 GUI, ECG-IR, OMOP CDM 5.5/5.4, HDF5, PostgreSQL, адаптеры (WFDB/PTB-XL/Chapman/MIT-BIH), QC, обработка |
| `tasks/vt_detection_on_holters/` | Детекция VT в Холтер-записях (`vt_holter`, 70 pytest-тестов, корпус, отчёты, статьи) — объединено из `DanilkaCrazy/VT_detection_on_Holters` |
| `tasks/ecg_detection/` | Классификация ЭКГ / Chapman-Shaoxing / AF-AFL (эксперименты 3.6.x, метрики, предсказания, модели) — объединено из `DanilkaCrazy/ECG_detection` |
| `docs/`, `tasks/plan.md`, `tasks/todo.md` | Спецификации, планы, чекпоинты, review и скриншоты |

Подробности происхождения объединённых задач — в `tasks/README.md`.

## Сборка и запуск

GUI является частью стандартной сборки. Используйте корневой preset:

```
cmake --preset msvc-x64
cmake --build --preset msvc-x64-release
```

Пресет фиксирует MSVC 2022 x64, Qt **6.8.1** (`C:/Qt/6.8.1/msvc2022_64`) и опциональный ONNX Runtime 1.32.0. Готовое приложение:

```
build/msvc-x64/elta_cardio_0.2/elta/Release/elta.exe
```

Режимы запуска: `elta.exe --mode demo|integrated --theme-light|--theme-dark --lang ru|en --screenshot <path> <page-index>`.

Тесты: `build/msvc-x64/elta_cardio_0.2/elta/Release/elta_tests.exe` — 26 наборов Qt Test (интеграционные наборы PostgreSQL запускаются при `ELTA_TEST_PGDATABASE`), отчёты в `%TEMP%/elta_suite_N.xml`.

## Контур данных

```
Исходный датасет (WFDB / CSV)
        → адаптер (WFDBAdapter / PtbxlAdapter)
        → ECG-IR (сигнал, каналы, RECORD/BEAT-аннотации, split)
        → HDF5 (физические массивы, атомарная публикация + SHA-256 проверка)
        → PostgreSQL (elta.* + OMOP CDM 5.5/5.4, журнал публикации, ecg_processing_run)
        → ELTA Data Studio (каталог, рабочая станция, QC, обработка)
```

- Два слоя: OMOP CDM для клинической семантики, HDF5 для массивов; `elta.*` — расширение для ECG-структуры и происхождения.
- Исходные файлы только читаются; `import_fingerprint` и SHA-256 манифест защищают от тихой подмены.
- Отсутствующая метка — `UNKNOWN`/`UNMAPPED`, никогда `NEGATIVE`; SNOMED CT не бандлится (RF2 поставляется пользователем).
- Производные сигналы сохраняются отдельно с `ecg_processing_run`, параметрами и версией алгоритма; исходный сигнал не перезаписывается.

## Экраны

| Раздел | Что есть |
| --- | --- |
| Главная | Реальные KPI из каталога (уникальные записи, датасеты, сигналы, QC), последние задачи |
| Проекты | Распределение записей по датасетам |
| Библиотека записей | Сканирование в фоне, группы/конфликты/дубликаты, асинхронный импорт с отменой и прогрессом, выбор hr/lr/оба для PTB-XL |
| Рабочая станция ЭКГ | Оконное чтение HDF5, 12 отведений с независимыми масштабами, дорожки, zoom/pan, курсор, воспроизведение |
| Сигнальная обработка | FIR-антиалиасинг, ресемплинг, выбор отведений, сохранение производного сигнала в HDF5/PostgreSQL |
| Диагностические метки | Импорт аннотаций, карточки исходной/нормализованной метки, подтверждение соответствий |
| Контроль качества | Реальные QC-правила по окну сигнала (fs, отведения, NaN, flatline, насыщение, пропуски, СКО) |
| Эксперименты | Сравнение метрик и согласия моделей; ЭКГ-анализ записи |
| Экспорт и интеграция | Поддерживаемые форматы |
| Профили | JSON-хранилище профилей, RU/EN, светлая и тёмная темы |

### Скриншоты

![Главная](docs/screenshots/home.png)

![Импорт данных](docs/screenshots/import.png)

![Рабочая станция ЭКГ](docs/screenshots/workstation.png)

![Сигнальная обработка](docs/screenshots/processing.png)

![Диагностические метки](docs/screenshots/labels.png)

![Эксперименты](docs/screenshots/experiments.png)

## Архитектура приложения

- `src/domain`, `src/ports` — типы и интерфейсы без I/O (`IRecordRepository`, `IImportService`, `ISignalStorage`).
- `src/adapters` — сканер, WFDB/PTB-XL, PostgreSQL/HDF5, демо-провайдер, JSON, ONNX, Python.
- `src/analysis` — метки, QC, ресемплинг, анализ сигнала (QRS/RR/ЧСС), метрики.
- `src/app` — composition root, `ImportService`/`ImportWorker`, `DerivedSignalService`, `QcService`, `MainWindow`.
- `src/gui` — страницы в едином визуальном стиле; GUI не читает форматы и SQL напрямую.

Полный дизайн: `docs/superpowers/specs/2026-12-17-ecg-ir-omop-contract.md`; план и ledger — в `tasks/plan.md`, `tasks/todo.md`, `docs/superpowers/plans/`.

## Честные ограничения

- Демо-режим и интегрированный режим разделены; демоданные не являются исследовательским результатом.
- Распределённой транзакции «HDF5 + PostgreSQL» нет; согласованность обеспечивается журналом `ecg_import_operation` и командой `recover`.
- Полное восстановление пользовательской сессии и управляемый GC HDF5 (с проверкой ссылок) — в плане следующих этапов.
- Большие исходные датасеты PhysioNet не хранятся в git; читаются по месту с манифестом SHA-256.
