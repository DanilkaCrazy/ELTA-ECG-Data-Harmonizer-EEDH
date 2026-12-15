# ELTA Cardio Analysis Platform Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the layered Qt 6 desktop application described in the design doc: dashboards with charts, recursive import, own ECG analysis (QRS/RR/HR/QC), local model inference with attention overlays, and two independent modes of experiment comparison.

**Architecture:** Keep the working prototype at `elta_cardio_0.2/elta` as the canonical project and restructure it into `domain`, `ports`, `adapters`, `analysis`, `gui`, `app`. GUI depends only on ports; demo/JSON adapters are replaceable by PostgreSQL/HDF5 and ONNX/Python runners. Long operations use QtConcurrent with cancellation and progress.

**Tech Stack:** C++20, MSVC 2022 x64, Qt 6.8.1 (`C:/Qt/6.8.1/msvc2022_64`), Qt Widgets + QtConcurrent + QtTest, CMake 4.5.1, Ninja, ONNX Runtime 1.32.0 native C++ (optional), Python 3.14 for the optional bridge.

**Spec:** `docs/superpowers/specs/2026-12-16-elta-cardio-analysis-platform-design.md`

## Global Constraints

- Язык C++20, MSVC 2022 x64, Qt 6.8.1 Widgets; не использовать Qt Charts и Qt WebEngine.
- Графики — собственные виджеты на `QPainter`.
- Исходные файлы датасетов только читаются; SHA-256 computes without modification.
- GUI не обращается напрямую к файлам форматов, SQL или HDF5 — только через порты.
- Отсутствующие каналы не заполняются нулём; `available` хранится явно.
- Отсутствие аннотации не означает отрицательный диагноз: `UNKNOWN`/`UNMAPPED` не превращаются в `NEGATIVE`.
- Исходные метки никогда не перезаписываются нормализованными.
- physical_mV = (digital − adc_zero) / gain; если gain или units неизвестны, калибровка не выполняется.
- Неоднозначные группы не объединяются автоматически; дубликаты помечаются, не удаляются.
- Фирменные цвета: `#00C6CE`, `#00A6DF`, `#087FC4`, фон `#F5FAFC`, поверхности `#FFFFFF`, текст `#303B45`, вторичный текст `#7C8994`, границы `#DCE8ED`, предупреждение `#E8A23A`, ошибка `#D95C64`, успех `#28A879`.
- Интерфейс на русском; DPI 100–200%; без «синих точек» и декоративных маркеров.
- Демоданные только в тестах и для проверки UI, не как исследовательский результат.
- Все пути в плане указаны относительно `D:\Pet projects\ELTA_cardio`.

## Review Focus

- `.hea` ссылается на отсутствующий `.dat` → группа `INCOMPLETE`, без тихого объединения. Тест: `test_incomplete_wfdb_group` в Task 2.
- `gain`/`units` неизвестны → калибровка не выполняется, `unit = ADU`, QC `WARNING`. Тест: `test_unknown_gain_no_calibration` в Task 5.
- Аннотации нет → метка `UNKNOWN`, а не `NEGATIVE`. Тест: `test_missing_annotation_is_unknown` в Task 4.
- Модель не отдаёт attention → пустой `attention` и честное сообщение в UI. Тест: `test_model_without_attention` в Task 10.
- Разные `fs`/time origin на дорожках → независимые шкалы, без молчаливой синхронизации. Тест: `test_independent_track_scales` в Task 8.
- Ошибка QT при неопределённом конце T → `UNAVAILABLE`, не выдуманное число. Тест: `test_qt_unavailable` в Task 5 (проверка контракта уровня B).

---

### Task 0: Baseline — git, сборка, исправление прототипа

**Files:**
- Modify: `elta_cardio_0.2/elta/src/main.cpp:150`
- Modify: `elta_cardio_0.2/elta/CMakeLists.txt`
- Create: `.gitignore` (modify existing root `.gitignore`)

**Interfaces:**
- Produces: собираемый бинарь `elta.exe`; CMake-таргет `elta_tests` с Qt Test.

- [ ] **Step 1: Confirm the existing build failure**

Run:
```
$cmake = 'C:\Users\User\AppData\Roaming\Python\Python314\Scripts\cmake.exe'; & $cmake --build 'D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/build-check' --config Release
```
Expected: FAIL with `C2446: нет преобразования "QFrame *" в "Workstation *"` in `main.cpp(150)`.

- [ ] **Step 2: Fix the ternary type**

In `elta_cardio_0.2/elta/src/main.cpp:150`, cast each branch to `QWidget*` (e.g. `static_cast<QWidget*>(...)`) so all three arms of the nested conditional have the same type.

- [ ] **Step 3: Add Qt Test to CMake**

In `elta_cardio_0.2/elta/CMakeLists.txt`: add `Test` to `find_package(Qt6 REQUIRED COMPONENTS ...)`, create `elta_tests` with `qt_add_executable`, link `Qt6::Test`, call `add_test(NAME elta_tests COMMAND elta_tests)` and `enable_testing()`.

- [ ] **Step 4: Verify build**

Run the Step 1 command.
Expected: BUILD SUCCESS; `build-check/Release/elta.exe` exists.

- [ ] **Step 5: Initialize git and commit baseline**

Run:
```
git init 'D:/Pet projects/ELTA_cardio'
git -C 'D:/Pet projects/ELTA_cardio' add -A
git -C 'D:/Pet projects/ELTA_cardio' commit -m "chore: baseline ELTA Cardio prototype and design docs"
```
Expected: initial commit created. (If the user does not want a repo, skip this step and all later `git commit` steps.)

### Task 1: Domain types and ports

**Files:**
- Create: `elta_cardio_0.2/elta/src/domain/types.h`
- Create: `elta_cardio_0.2/elta/src/domain/types.cpp`
- Create: `elta_cardio_0.2/elta/src/ports/ports.h`
- Test: `elta_cardio_0.2/elta/tests/test_domain.cpp`

**Interfaces:**
- Consumes: nothing.
- Produces: `struct Channel { int index; QString sourceName; QString canonicalLead; QString unit; double gain; double adcZero; bool available; };` with `gain = qSNaN()`, `available = true`.
- Produces: `struct SignalBuffer { QVector<QVector<float>> channels; double nativeFs; };` (axis order `[channel][sample]`).
- Produces: `struct EcgRecord { QUuid id; QString sourceKey; QString datasetId; QString sourcePath; SignalBuffer signal; QVector<Channel> channels; double duration() const; };` where `duration()` returns `signal.channels.value(0).size() / signal.nativeFs` and `0` when `nativeFs <= 0`.
- Produces: `struct AttentionRegion { QString lead; int sampleStart; int sampleEnd; double score; QString label; };`
- Produces: `struct ClassScore { QString label; double probability; };` and `struct TimelineItem { double timeStart, timeEnd; QString label; double probability; };`
- Produces: `struct Prediction { QString modelId; QVector<ClassScore> classes; QVector<TimelineItem> timeline; QVector<AttentionRegion> attention; QVector<double> perLeadWeights; };`
- Produces: `enum class LabelStatus { Positive, Negative, Unknown, Unmapped, ReviewRequired, Confirmed };` and `struct ReferenceLabel { QString sourceCode, sourceSystem, canonicalConcept; LabelStatus status; };`
- Produces: `struct QcResult { QString rule, status, value; };` and `struct QcReport { QUuid recordId; QVector<QcResult> results; QString overallStatus; };`
- Produces: `struct MetricsResult { QString metric; double value; QString scope; };` and `struct AgreementResult { QString pair; double value; QString method; };`
- Produces: `struct Experiment { QUuid id; QString name; QString modelId; QVector<QUuid> recordIds; QVariantMap parameters; QString version; };`
- Produces: ports `IRecordRepository`, `IModelRegistry`, `IModelRunner`, `IExperimentStore`, `ILabelStore`, `IQcStore` — each a pure abstract class with virtual destructor and the methods used by later tasks (exact signatures are the ones consumed in Tasks 3, 10, 11).
- Produces: `double calibrate(double digital, double gain, double adcZero)` returning NaN when `gain` is not finite or `gain <= 0`.

- [ ] **Step 1: Write failing tests**

In `tests/test_domain.cpp`, use Qt Test (`Q_OBJECT`, `private slots:`): `test_duration()` with 2 channels × 1000 samples at 250 Hz expects `4.0`; `test_calibrate()` expects `(2048-1024)/200 = 5.12` and NaN for `gain = 0`; `test_channel_defaults()` expects NaN gain and `available == true`.

- [ ] **Step 2: Run tests, verify failure**

Run: `& $cmake --build '.../build-check' --config Release --target elta_tests` then `& '.../build-check/Release/elta_tests.exe'`.
Expected: compile FAIL — types not defined.

- [ ] **Step 3: Implement types, helpers and ports**

Create the files above with exactly the signatures in Interfaces. Keep `types.cpp` to non-template helpers only.

- [ ] **Step 4: Run tests, verify pass**

Expected: 3 tests PASS.

- [ ] **Step 5: Commit**

`git add .../src/domain .../src/ports .../tests/test_domain.cpp .../CMakeLists.txt && git commit -m "feat: domain types and ports"`

### Task 2: Recursive scanner and WFDB annotation reader

**Files:**
- Create: `elta_cardio_0.2/elta/src/adapters/scan/scanner.h`
- Create: `elta_cardio_0.2/elta/src/adapters/scan/scanner.cpp`
- Create: `elta_cardio_0.2/elta/src/adapters/wfdb/annotation_reader.h`
- Create: `elta_cardio_0.2/elta/src/adapters/wfdb/annotation_reader.cpp`
- Test: `elta_cardio_0.2/elta/tests/test_scan.cpp`

**Interfaces:**
- Consumes: `EcgRecord`, `QcResult` from Task 1.
- Produces: `struct ScanGroup { QString key, type, state; QStringList files; bool duplicate; };` and `struct ScanResult { QVector<ScanGroup> groups; int files; };`
- Produces: `ScanResult scanDirectory(const QString& root);` — recursive, signature-based format detection, WFDB grouping by `.hea` references, `INCOMPLETE` when referenced signal missing, `.atr` alone → `AnnotationSet` without signal, conflicts never merged, duplicates marked by SHA-256.
- Produces: `enum class AnnotationCategory { Beat, Qrs, Rhythm, Waveform, SignalQuality, Diagnostic };` and `struct WfdbAnnotation { int sample; QString type; AnnotationCategory category; };`
- Produces: `QVector<WfdbAnnotation> readWfdbAnnotations(const QString& path, QString* error);` — parses WFDB annotation files; unknown type → `SignalQuality` with `type` preserved; returns empty plus error on unreadable file.

- [ ] **Step 1: Write failing tests**

`test_incomplete_wfdb_group()`: temp dir with `100.hea` referencing `100.dat` but no `.dat` → group state `INCOMPLETE`, one group only.
`test_duplicate_marked_not_merged()`: two identical `.csv` files under different subdirs → both groups present, `duplicate == true`, never combined.
`test_annotation_categories()`: write a minimal WFDB annotation byte stream with a `N` beat and `AFIB` rhythm → category `Beat` and `Rhythm` respectively.

- [ ] **Step 2: Run tests, verify failure** (undefined reference).

- [ ] **Step 3: Implement scanner and annotation reader**

Move the logic of the existing `src/Scanner.h` into `scanner.cpp`, keeping its rules verbatim; implement the annotation byte parser per WFDB format (sample offset in 2-byte big-endian, type code low byte).

- [ ] **Step 4: Run tests, verify pass** — 3 tests PASS.

- [ ] **Step 5: Commit** — `feat: recursive scanner and WFDB annotations`.

### Task 3: Demo provider and JSON storage

**Files:**
- Create: `elta_cardio_0.2/elta/src/adapters/demo/demo_provider.h/.cpp`
- Create: `elta_cardio_0.2/elta/src/adapters/storage/json_store.h/.cpp`
- Test: `elta_cardio_0.2/elta/tests/test_storage.cpp`

**Interfaces:**
- Consumes: `EcgRecord`, `Experiment`, `Prediction`, `ReferenceLabel`, `QcReport` from Task 1.
- Produces: `class DemoRecordRepository : public IRecordRepository` with `QVector<EcgRecord> records() const` returning deterministic synthetic records (10 channels, 500 Hz, 10 s) — used only by tests and UI.
- Produces: `class JsonExperimentStore : public IExperimentStore` with `bool save(const Experiment&, const QVector<Prediction>&)`, `QPair<Experiment, QVector<Prediction>> load(const QUuid&)`, writing atomically via temp file + `QFile::rename`.
- Produces: `class JsonModelRegistry : public IModelRegistry` with `bool add(const QString& manifestPath)`, `QVector<ModelSpec> models() const`, validating `path`, `format`, `inputName`, `outputNames`.

- [ ] **Step 1: Write failing tests**

`test_experiment_roundtrip()`: save an `Experiment` with two predictions into `QTemporaryDir`, load it back, assert equal ids, modelIds and class counts.
`test_atomic_no_corruption()`: write a malformed JSON over the target path, then `save()`, assert `load()` succeeds.
`test_model_registry_rejects_bad_manifest()`: manifest without `inputName` → `add()` returns false.

- [ ] **Step 2–4: Run fail → implement → run pass** (3 tests PASS).

- [ ] **Step 5: Commit** — `feat: demo provider and JSON storage`.

### Task 4: Label engine

**Files:**
- Create: `elta_cardio_0.2/elta/src/analysis/labels/label_engine.h/.cpp`
- Test: `elta_cardio_0.2/elta/tests/test_labels.cpp`

**Interfaces:**
- Consumes: `WfdbAnnotation`, `AnnotationCategory` from Task 2; `ReferenceLabel`, `LabelStatus` from Task 1.
- Produces: `class LabelEngine` with `QVector<ReferenceLabel> importAnnotations(const QVector<WfdbAnnotation>&)` mapping `Beat`/`Qrs`/`Rhythm`/`Diagnostic` to source labels while preserving the raw `type` string, and `bool setStatus(ReferenceLabel&, LabelStatus, const QString& author, const QString& rationale)` appending an audit entry to `src/analysis/labels/label_history.cpp`-backed store.
- Produces: `QString canonicalConcept(const QString& sourceCode)` returning empty string when no mapping is registered (→ `Unmapped`).

- [ ] **Step 1: Write failing tests**

`test_missing_annotation_is_unknown()`: import an empty annotation vector → one `ReferenceLabel` with `status == Unknown`, never `Negative`.
`test_original_code_preserved_after_mapping()`: import `V`, map to canonical `PVC`, assert `sourceCode == "V"` and `status == Confirmed`.
`test_unmapped_status()`: unknown code → `status == Unmapped` and empty canonicalConcept.

- [ ] **Step 2–4: Run fail → implement → run pass**.

- [ ] **Step 5: Commit** — `feat: label engine with provenance`.

### Task 5: QC engine and calibration rules

**Files:**
- Create: `elta_cardio_0.2/elta/src/analysis/qc/qc_engine.h/.cpp`
- Test: `elta_cardio_0.2/elta/tests/test_qc.cpp`

**Interfaces:**
- Consumes: `EcgRecord`, `QcResult`, `QcReport` from Task 1; `calibrate()` from Task 1.
- Produces: `enum class QcProfile { RhythmAnalysis, BeatClassification, MorphologyAnalysis, TwelveLeadAnalysis, GeneralMlTraining };`
- Produces: `class QcEngine` with `QcReport evaluate(const EcgRecord&, QcProfile)` running rules `FILE_MISSING`, `HEADER_INVALID`, `SIGNAL_DECODE_FAIL`, `FS_UNKNOWN`, `GAIN_UNKNOWN`, `UNIT_UNKNOWN`, `NONFINITE_VALUES`, `CHANNEL_COUNT_MISMATCH`, `ANNOTATION_OUT_OF_RANGE`, `POSSIBLE_DUPLICATE`, `LABEL_UNMAPPED`; each `QcResult` carries `rule`, `status` (`PASS`/`WARNING`/`ERROR`/`INFO`), `value`.
- Produces: `bool fitFor(const QcReport&, QcProfile)` — a two-channel record passes `RhythmAnalysis` but fails `TwelveLeadAnalysis`.

- [ ] **Step 1: Write failing tests**

`test_unknown_gain_no_calibration()`: channel with NaN gain → `QcResult` `GAIN_UNKNOWN = WARNING` and `calibrate(100, NaN, 0)` is NaN.
`test_profile_specific_fitness()`: 2-channel record → `fitFor(RhythmAnalysis) == true`, `fitFor(TwelveLeadAnalysis) == false`.
`test_nonfinite_warning()`: signal containing `NAN` → `NONFINITE_VALUES` present with `WARNING` or `ERROR`.
`test_qt_unavailable_contract()`: заглушка `MorphologyAnalyzer` возвращает строковую константу `"UNAVAILABLE"`, если конец зубца T не передан; проверить константу, а не число (уровень B пока только контракт).

- [ ] **Step 2–4: Run fail → implement → run pass**.

- [ ] **Step 5: Commit** — `feat: QC engine with fitness profiles`.

### Task 6: Signal analyzer — level A

**Files:**
- Create: `elta_cardio_0.2/elta/src/analysis/signal/signal_analyzer.h/.cpp`
- Test: `elta_cardio_0.2/elta/tests/test_signal.cpp`

**Interfaces:**
- Consumes: `EcgRecord` from Task 1.
- Produces: `struct RPeak { int sample; double amplitude; int channelIndex; };`
- Produces: `struct SignalAnalysis { QVector<RPeak> rPeaks; QVector<int> rrIntervals; QVector<double> instantaneousHr; double meanHr; QVector<QcResult> quality; QVector<Episode> episodes; QVector<bool> leadAvailability; };`
- Produces: `struct Episode { int startSample, endSample; QString metrics; };`
- Produces: `class SignalAnalyzer` with `SignalAnalysis analyze(const EcgRecord&, double episodeWindowSeconds = 0.0)`; when `episodeWindowSeconds <= 0` a single episode covers the whole record; otherwise `window * fs` samples per episode with per-episode metrics.
- Produces: `QRS detection` via fixed adaptive threshold with parameters recorded in `Episode::metrics` (method name and version constant `"elta_qrs_adaptive_v1"`).

- [ ] **Step 1: Write failing tests**

`test_r_peaks_on_synthetic()`: 250 Hz, 10 s synthetic signal with R peaks every 250 samples → detected peak count within ±1 and each detected sample within ±3 of expected.
`test_rr_and_hr()`: RR vector all 250 samples at 250 Hz → `meanHr == 60.0` within 0.5.
`test_full_record_default_episode()`: `episodeWindowSeconds = 0` → exactly one `Episode` spanning all samples.
`test_configurable_episode_window()`: `episodeWindowSeconds = 10` on a 30 s record → 3 episodes.
`test_lead_availability_mask()`: one channel with all NaN → corresponding `leadAvailability` entry is false and no zeros were substituted.

- [ ] **Step 2–4: Run fail → implement → run pass**.

- [ ] **Step 5: Commit** — `feat: ECG signal analyzer level A`.

### Task 7: Chart widgets

**Files:**
- Create: `elta_cardio_0.2/elta/src/gui/common/chart_canvas.h/.cpp`
- Create: `elta_cardio_0.2/elta/src/gui/common/line_chart.h/.cpp`
- Create: `elta_cardio_0.2/elta/src/gui/common/bar_chart.h/.cpp`
- Create: `elta_cardio_0.2/elta/src/gui/common/histogram.h/.cpp`
- Create: `elta_cardio_0.2/elta/src/gui/common/heatmap_row.h/.cpp`
- Test: `elta_cardio_0.2/elta/tests/test_charts.cpp`

**Interfaces:**
- Consumes: plain `QVector<double>` series.
- Produces: `class LineChart : public QWidget` with `void setSeries(const QVector<double>&, const QString& title)` and `void setThreshold(double)`; draws axes, grid and line on `QPainter`, no 3D.
- Produces: `class BarChart : public QWidget` with `void setValues(const QVector<double>&, const QStringList& labels)`.
- Produces: `class Histogram : public QWidget` with `void setValues(const QVector<double>&, int bins)`.
- Produces: `class HeatmapRow : public QWidget` with `void setValues(const QVector<double>&, const QStringList& labels)` using success/warning/error colors from Global Constraints.

- [ ] **Step 1: Write failing tests**

`test_line_chart_mapping()`: `setSeries({0,1,2,3}, "HR")` then assert `series().size() == 4` and `threshold()` defaults to NaN.
`test_bar_chart_labels()`: labels size equals values size; empty input does not crash `show()` in `QApplication`.
`test_histogram_bins()`: 100 values, 10 bins → `binCount() == 10`.

- [ ] **Step 2–4: Run fail → implement → run pass**.

- [ ] **Step 5: Commit** — `feat: custom QPainter chart widgets`.

### Task 8: Workstation with attention overlays

**Files:**
- Create: `elta_cardio_0.2/elta/src/gui/workstation/track_view.h/.cpp`
- Create: `elta_cardio_0.2/elta/src/gui/workstation/workstation.h/.cpp`
- Test: `elta_cardio_0.2/elta/tests/test_workstation.cpp`

**Interfaces:**
- Consumes: `EcgRecord`, `AttentionRegion`, `SignalAnalysis` from Tasks 1 and 6; chart widgets from Task 7.
- Produces: `class TrackView : public QWidget` with `void setRecords(const QVector<EcgRecord>&)`, `void setAttention(const QVector<AttentionRegion>&)`, `void setStart(double)`, `void setSpan(double)`; draws min-max LOD envelope, translucent attention bands and cursor.
- Produces: `class Workstation : public QWidget` with `bool openRecord(const EcgRecord&)` (max 6 tracks), `void setAttentionFor(const QUuid&, const QVector<AttentionRegion>&)` and `void saveSession(const QString&)` / `bool loadSession(const QString&)`.

- [ ] **Step 1: Write failing tests**

`test_attention_bands_visible()`: one record 10 s, attention region 2–3 s, `setStart(0)`, `setSpan(5)` → `visibleAttentionCount() == 1`.
`test_independent_track_scales()`: two records with `nativeFs` 250 and 500 → `horizontalSpan()` shared, `verticalScale(0)` and `verticalScale(1)` differ after user zoom on one track; no implicit resampling.
`test_session_roundtrip()`: open two records, save session, load into new Workstation → `trackCount() == 2`.

- [ ] **Step 2–4: Run fail → implement → run pass**.

- [ ] **Step 5: Commit** — `feat: workstation with attention overlays`.

### Task 9: Dashboards for all sections

**Files:**
- Create: `elta_cardio_0.2/elta/src/gui/dashboards/home_dashboard.h/.cpp`
- Create: `elta_cardio_0.2/elta/src/gui/dashboards/import_dashboard.h/.cpp`
- Create: `elta_cardio_0.2/elta/src/gui/dashboards/projects_dashboard.h/.cpp`
- Create: `elta_cardio_0.2/elta/src/gui/dashboards/labels_dashboard.h/.cpp`
- Create: `elta_cardio_0.2/elta/src/gui/dashboards/qc_dashboard.h/.cpp`
- Create: `elta_cardio_0.2/elta/src/gui/dashboards/export_dashboard.h/.cpp`
- Test: `elta_cardio_0.2/elta/tests/test_dashboards.cpp`

**Interfaces:**
- Consumes: `IRecordRepository`, `IExperimentStore`, `ILabelStore`, `IQcStore` via constructor injection; chart widgets from Task 7.
- Produces: each dashboard is a `QWidget` with `void refresh()` reading from injected ports; no direct file/SQL access.
- Produces: `HomeDashboard` shows 4 KPI cards (projects, records, datasets, records requiring review), import-trend line chart, HR-distribution histogram, datasets table and recent tasks table.
- Produces: `ImportDashboard` shows funnel (files→groups→imported→QC), group table with filters, duplicates and unknown formats.

- [ ] **Step 1: Write failing tests**

`test_home_kpis_from_port()`: inject `DemoRecordRepository` with 12 records → KPI label text contains `12`.
`test_import_dashboard_filters()`: inject a `ScanResult` with one conflict group → filter "Конфликт" shows 1 row, "Все" shows all.
`test_no_blue_dots()`: walk `findChildren<QWidget*>()` and assert no object name contains `blueDot`/`marker` — guards against decorative artifacts from the mockups.

- [ ] **Step 2–4: Run fail → implement → run pass**.

- [ ] **Step 5: Commit** — `feat: dashboards for all sections`.

### Task 10: Model registry and runners

**Files:**
- Create: `elta_cardio_0.2/elta/src/adapters/onnx/onnx_runner.h/.cpp`
- Create: `elta_cardio_0.2/elta/src/adapters/python/python_runner.h/.cpp`
- Create: `elta_cardio_0.2/elta/src/adapters/demo/demo_model.h/.cpp`
- Create: `elta_cardio_0.2/elta/python/elta_model_runner.py`
- Create: `elta_cardio_0.2/elta/models/models.json`
- Test: `elta_cardio_0.2/elta/tests/test_models.cpp`

**Interfaces:**
- Consumes: `ModelSpec` from Task 3, `EcgRecord`, `Prediction`, `AttentionRegion` from Task 1.
- Produces: `class IModelRunner` implementation `OnnxModelRunner` with `bool load(const ModelSpec&, QString* error)` and `Prediction run(const EcgRecord&, const QVariantMap& config)`; uses `Ort::Env`, `Ort::SessionOptions`, `Ort::Session`, `Ort::Value::CreateTensor<float>`, `session.Run(...)` and reads outputs with `GetTensorData<float>()` / `GetTensorTypeAndShapeInfo()`.
- Produces: `class TorchScriptPythonRunner` — same interface, launches `python/elta_model_runner.py` via `QProcess`, JSON in/out, timeout, cancellation.
- Produces: `class DemoModelRunner` — deterministic `Prediction` with non-empty attention, works without Python.
- Produces: `ModelSpec` fields: `id, name, format ("onnx"|"torchscript"|"python"), path, inputName, inputShape, outputNames, classLabels, version`.

- [ ] **Step 1: Write failing tests**

`test_demo_model_contract()`: `DemoModelRunner` on a synthetic record returns non-empty `classes`, `timeline` and `attention`, each region's `sampleEnd > sampleStart`.
`test_model_without_attention()`: a `ModelSpec` with no attention output → `Prediction.attention.isEmpty()` and `meta` contains warning `attention_unavailable`.
`test_manifest_validation()`: `JsonModelRegistry::add()` rejects manifest missing `outputNames`.

- [ ] **Step 2: Run tests, verify failure** (classes undefined).

- [ ] **Step 3: Implement runners and Python script**

Download NuGet `Microsoft.ML.OnnxRuntime` **1.32.0** win-x64 native into `third_party/onnxruntime`, extract with `tar.exe -xf` (nupkg is a ZIP), wire optional CMake `find_path`/`find_library` guarded by `ELTA_WITH_ONNX`. Implement Python runner using `torch.jit.load` and numpy, reading a JSON request from argv and printing one JSON line.

- [ ] **Step 4: Run tests, verify pass** — 3 tests PASS; build with `-DELTA_WITH_ONNX=ON` also succeeds.

- [ ] **Step 5: Commit** — `feat: model registry, ONNX and Python runners`.

### Task 11: Experiment and metrics engine — two independent modes

**Files:**
- Create: `elta_cardio_0.2/elta/src/analysis/metrics/evaluation_engine.h/.cpp`
- Test: `elta_cardio_0.2/elta/tests/test_metrics.cpp`

**Interfaces:**
- Consumes: `Experiment`, `Prediction`, `ReferenceLabel`, `MetricsResult`, `AgreementResult` from Task 1.
- Produces: `struct EvaluationInput { QVector<Prediction> predictions; QVector<ReferenceLabel> references; QVector<QUuid> recordIds; QVariantMap splitPolicy; };`
- Produces: `class EvaluationEngine` with `QVector<MetricsResult> evaluateAgainstReference(const EvaluationInput&)` returning `Accuracy`, `Precision`, `Recall`, `Specificity`, `F1`, `MacroF1`, `WeightedF1`, `AUROC`, `AUPRC`, `ConfusionMatrix`; and `QVector<AgreementResult> evaluateAgreement(const QVector<QVector<QString>>& perModelLabels)` returning `FullAgreementPercent`, `PairwiseMatrix`, `CohenKappa`, `FleissKappa`, `PerClassAgreement`, `Jaccard`, `HammingLoss`, `ReviewList`.
- Produces: reference-based metrics skip records whose `ReferenceLabel::status` is `Unknown`, `Unmapped` or `ReviewRequired`.
- Produces: `QVector<QUuid> patientAwareSplit(const QVector<QUuid>&, const QStringList& patientIds)` and `QVector<QUuid> leaveOneSourceOut(const QVector<QUuid>&, const QStringList& sourceIds)`.

- [ ] **Step 1: Write failing tests**

`test_reference_mode_skips_unknown()`: 4 records, one `Unknown` reference → metrics computed over 3 only.
`test_known_metric_values()`: 2 classes, predictions `[A,A,B]`, references `[A,A,A]` → `Accuracy == 2.0/3.0` within 1e-6, `Recall(A) == 1.0`.
`test_agreement_modes_independent()`: two models agree on 9/10 records → `FullAgreementPercent == 90.0`, Cohen's Kappa computed and stored in a separate `AgreementResult`, not a `MetricsResult`.
`test_patient_aware_split()`: two records from the same patient never land in different folds.

- [ ] **Step 2–4: Run fail → implement → run pass**.

- [ ] **Step 5: Commit** — `feat: evaluation engine with two independent modes`.

### Task 12: Experiment comparison UI and analysis view

**Files:**
- Create: `elta_cardio_0.2/elta/src/gui/experiments/experiment_page.h/.cpp`
- Create: `elta_cardio_0.2/elta/src/gui/experiments/comparison_view.h/.cpp`
- Create: `elta_cardio_0.2/elta/src/gui/analysis/analysis_view.h/.cpp`
- Test: `elta_cardio_0.2/elta/tests/test_experiments_ui.cpp`

**Interfaces:**
- Consumes: `EvaluationEngine`, `SignalAnalysis`, `Prediction`, chart widgets from Tasks 6, 7, 11.
- Produces: `class ComparisonView : public QWidget` with `void setResults(const QVector<MetricsResult>&, const QVector<AgreementResult>&)`; renders grouped bars for metrics and an agreement matrix table with separate headings.
- Produces: `class AnalysisView : public QWidget` with `void setAnalysis(const SignalAnalysis&)` and `void setPredictions(const QVector<Prediction>&)`; panels: lead progression, rhythm, morphology, signal quality, maximal complexes, lead involvement, episode overview, comparison table.

- [ ] **Step 1: Write failing tests**

`test_comparison_separates_modes()`: inject 3 `MetricsResult` and 2 `AgreementResult` → `metricRowCount() == 3`, `agreementRowCount() == 2`, separate headers.
`test_analysis_view_sections()`: `setAnalysis()` on a 10-s synthetic analysis → `sectionCount() == 8` and no section is empty.
`test_episode_window_default()`: analysis view shows one episode covering the full record when the window is 0.

- [ ] **Step 2–4: Run fail → implement → run pass**.

- [ ] **Step 5: Commit** — `feat: experiment comparison and analysis view`.

### Task 13: Application wiring and end-to-end verification

**Files:**
- Modify: `elta_cardio_0.2/elta/src/app/main.cpp` (replace with composition root)
- Create: `elta_cardio_0.2/elta/src/app/main_window.h/.cpp`
- Modify: `elta_cardio_0.2/elta/CMakeLists.txt`
- Modify: `elta_cardio_0.2/elta/theme.qss`
- Modify: `elta_cardio_0.2/elta/README.md`
- Test: `elta_cardio_0.2/elta/tests/test_integration.cpp`

**Interfaces:**
- Consumes: all dashboards, Workstation, AnalysisView, ComparisonView, adapters and ports.
- Produces: 8-item navigation: Главная, Проекты, Библиотека записей, Рабочая станция ЭКГ, Диагностические метки, Контроль качества, Эксперименты, Экспорт и интеграция.
- Produces: `MainWindow` injects `DemoRecordRepository`, `JsonExperimentStore`, `JsonModelRegistry` by default; ONNX/Python runners are selected in the model dialog.

- [ ] **Step 1: Write failing integration test**

`test_all_sections_construct()`: create `QApplication`, `MainWindow`, iterate `nav->count() == 8`, click each row, assert current widget is not null and no crash.
`test_no_decorative_markers()`: assert no widget in `MainWindow` has an object name matching `(?i)dot|marker|decor`.

- [ ] **Step 2: Run test, verify failure**.

- [ ] **Step 3: Wire the application**

Replace `main.cpp` with a composition root; `MainWindow` owns a `QStackedWidget`, navigation, and a background task panel showing progress/cancel/report id. Apply the firm colors from Global Constraints in `theme.qss` and replace placeholder text from the prototype.

- [ ] **Step 4: Build and run full verification**

Run:
```
& $cmake --build '.../build-check' --config Release -j 4
& '.../build-check/Release/elta_tests.exe'
```
Expected: build SUCCESS, all tests PASS, then launch `elta.exe` manually and confirm: recursive scan of a folder with `.hea/.dat/.atr`, level-A analysis, demo model with attention bands, second experiment and comparison table.

- [ ] **Step 5: Update README and commit**

Document toolchain paths, ONNX download, model manifest schema and how to run tests. Commit: `feat: wire application and verify end-to-end`.

---

## Self-Review (completed 2026-12-16)

- **Spec coverage:** all 16 design sections map to Tasks 0–13. Deferred level-B morphology and full ontology appear as explicit stubs (`UNAVAILABLE` contract, empty canonicalConcept) with tests.
- **Step scan:** each step is one action; no TBD lines; algorithm bodies included only where the adaptive-QRS threshold and WFDB byte layout are not determined by signatures.
- **Type consistency:** `Prediction`, `AttentionRegion`, `ReferenceLabel`, `QcResult`, `Experiment`, `MetricsResult`, `AgreementResult` names and fields are identical across Tasks 1–13.
- **Review Focus:** six risk inputs each have a named test in an owning task.
- **Proportion:** plan is shorter than the code it describes; no full file transcripts.
