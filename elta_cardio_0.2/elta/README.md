# ELTA Cardio 0.2

Исследовательская настольная среда для ЭКГ: рекурсивное сканирование, импорт,
собственный анализ сигнала (QRS/RR/ЧСС), контроль качества, метки, локальные модели
с наложениями внимания и сравнение экспериментов. Не является клинической системой.

## Сборка

Требуется MSVC 2022 x64, CMake 3.24+, Qt 6.8.1 (`C:/Qt/6.8.1/msvc2022_64`).
ONNX Runtime 1.32.0 скачивается в `third_party/onnxruntime` и подключается опцией `ELTA_WITH_ONNX`.

```
cmake -S . -B build-check -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH=C:/Qt/6.8.1/msvc2022_64 -DELTA_WITH_ONNX=ON
cmake --build build-check --config Release
```

Для запуска добавить в PATH `C:/Qt/6.8.1/msvc2022_64/bin` и
`third_party/onnxruntime/runtimes/win-x64/native`.

## Тесты

Qt Test, 13 наборов. Отчёты пишутся в `%TEMP%/elta_suite_N.xml`:

```
build-check/Release/elta_tests.exe
```

## Манифест модели

`models/models.json` — JSON с полями `id`, `name`, `format` (`onnx`, `torchscript`, `python`, `demo`),
`path`, `inputName`, `inputShape`, `outputNames`, `classLabels`, `version`.
ONNX-раннер подаёт тензор формы `[1, channels, samples]`; первый выход читается как logits,
второй — как веса внимания. Для TorchScript используется `python/elta_model_runner.py`.

## Структура

- `src/domain`, `src/ports` — типы и интерфейсы, без I/O.
- `src/adapters` — сканер, WFDB, демоданные, JSON, ONNX, Python.
- `src/analysis` — метки, QC, сигнал, метрики.
- `src/gui` — дашборды, рабочая станция, анализ, сравнение экспериментов.
- `src/app` — точка входа и главное окно.

Исходные файлы датасетов только читаются; демоданные используются только в тестах и для проверки UI.
