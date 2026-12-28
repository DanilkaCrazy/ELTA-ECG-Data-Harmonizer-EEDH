# Chapman Unified AFIB/AFL Benchmark Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a balanced Chapman-only AFIB/AFL dataset, run every existing classical and neural model under one protocol, and unify the winner into a standalone runner.

**Architecture:** New self-contained folder `chapman_unified/` inside the existing git repo; it reuses (never copies) modules from `../src/ecgdet`. A derived-bundle stage produces RR / atrial residual / lead mask / expert features / 250 Hz signals once; classical and neural benchmarks consume the same split and threshold protocol.

**Tech Stack:** Python 3.14, numpy/pandas/scipy, wfdb, scikit-learn, CatBoost, XGBoost, PyTorch 2.14 CPU.

**Spec:** `docs/superpowers/specs/2026-11-22-chapman-unified-benchmark-design.md`

## Global Constraints

- Raw data root (read-only): `D:\ИТМО\Разработка нейросетевого алгоритма детекции и классификации нарушений ритма сердца\ECG_detection_1\ECG_detection\data\raw\chapman\physionet.org\files\ecg-arrhythmia\1.0.0\WFDBRecords`
- `#Dx`: `164889003` → AFIB=1; `164890007` → AFL=0; both codes → exclude; `164934002` (T-wave change) is NOT a target code.
- Balance: randomly subsample AFL to the AFIB count with `np.random.default_rng(42)`.
- Split: stratified record-level 60/20/20 train/val/test, seed 42; Chapman has no true patient id — document record-level bootstrap in all reports.
- WFDB `p_signal` is sample-major and already physical: transpose to (leads, samples); never reapply `adc_gain`.
- Per-lead z-score statistics fitted on TRAIN only; threshold chosen on VAL only; test evaluated once per frozen model.
- Neural signals: anti-alias 500 → 250 Hz, length 2500. Classical features: original 500 Hz / 5000 samples.
- Reuse `ecgdet.external_evaluation.evaluate_predictions` / `select_threshold` and `ecgdet.reliability.expected_calibration_error`.
- Every script must insert `../src` into `sys.path` before importing `ecgdet`.

## Review Focus

- `#Dx` with both AFIB and AFL or only T-wave change → excluded, never silently labelled (Task 1 test).
- Record-level split leakage / overlapping ids → `assert_no_leakage` must pass before any training (Task 1 test).
- Per-lead z-score fitted on val/test → must be impossible; frozen stats applied identically (Task 2 test).
- Model threshold tuned on test → must be impossible; select on val only (Tasks 3 & 4 tests).
- Multi-input nets receiving wrong-length RR / residual / mask → shape assertions before training (Task 4 test).

---

### Task 1: Balanced Chapman dataset builder

**Files:**
- Create: `chapman_unified/src/dataset.py`
- Create: `chapman_unified/scripts/build_dataset.py`
- Create: `chapman_unified/tests/test_dataset.py`

**Interfaces:**
- Produces: `build_balanced_dataset(raw_root: Path, out_dir: Path, seed: int = 42) -> dict` writing `X.npy` (N,12,5000) float32, `y.npy`, `meta.csv`, `split.csv`, `stats.json`; returns stats with `n_afib`, `n_afl`, counts by split.
- `load_labels(header_path: Path) -> dict` with keys `codes`, `label` (1/0/None), `status`.

- [ ] **Step 1: Write failing tests** — `test_load_labels_afib`, `test_load_labels_afl`, `test_load_labels_both_is_ambiguous`, `test_load_labels_twave_is_not_target`, `test_balanced_counts_and_no_split_overlap` (use a tmp_path with 4 fake `.hea` files: 2 AFIB, 2 AFL; assert equal class counts and disjoint split id sets).
- [ ] **Step 2: Run `pytest chapman_unified/tests/test_dataset.py -q`; expect FAIL (module not found).**
- [ ] **Step 3: Implement `load_labels` and `build_balanced_dataset`** — parse `#Dx` with regex, balance via `default_rng(seed).choice`, stratified split with `StratifiedShuffleSplit` or equivalent, call `ecgdet.split_integrity.assert_no_leakage`, write arrays + CSVs + stats.
- [ ] **Step 4: Run the tests; expect PASS.**
- [ ] **Step 5: Commit** `git add chapman_unified && git commit -m "feat(chapman): balanced dataset builder"`.

### Task 2: Shared derived bundle (RR, residual, mask, expert, 250 Hz)

**Files:**
- Create: `chapman_unified/src/bundle.py`
- Create: `chapman_unified/scripts/build_bundle.py`
- Create: `chapman_unified/tests/test_bundle.py`

**Interfaces:**
- Consumes: Task 1 `X.npy`, `meta.csv`, `split.csv`.
- Produces: `build_bundle(data_dir: Path, out_dir: Path) -> dict` writing `bundle.npz` with keys `sig250` (N,12,2500), `rr20` (N,20), `rr40` (N,40), `residual` (N,12,2500), `mask` (N,12), `expert` (N,67), `names` (list of classical feature names), `features` (N,514) float32.
- `fit_per_lead_stats(x, train_idx)` / `apply_per_lead_stats(x, stats)` with train-only fitting.

- [ ] **Step 1: Write failing tests** — `test_resample_is_antialiased` (200 Hz component must not appear at 50 Hz after 500→250), `test_per_lead_stats_frozen_across_splits` (applying stats must not mutate them), `test_bundle_shapes_and_no_nan_rows`.
- [ ] **Step 2: Run the test file; expect FAIL.**
- [ ] **Step 3: Implement `bundle.py`** using `ecgdet.dataset_harmonization.decimate_signal`, `ecgdet.atrial_signal_analysis.multi_lead_qrs`, `ecgdet.atrial_residual.extract_atrial_residual`, `ecgdet.lead_quality_audit.build_lead_mask`, `ecgdet.expert_af_afl.extract_advanced_features`, `ecgdet.time_frequency` / `organization` for TF features. Impute NaN features with TRAIN medians. Use `joblib.Parallel(n_jobs=8)`.
- [ ] **Step 4: Run tests; expect PASS. Run `python chapman_unified/scripts/build_bundle.py` on the real dataset; expect `bundle.npz` with finite features.**
- [ ] **Step 5: Commit** `git commit -m "feat(chapman): shared derived bundle"`.

### Task 3: Classical benchmark

**Files:**
- Create: `chapman_unified/scripts/benchmark_classical.py`
- Create: `chapman_unified/tests/test_benchmark_classical.py`

**Interfaces:**
- Consumes: Task 2 `bundle.npz` (`features`, `meta`, `split`).
- Produces: `MODEL_FACTORIES` dict with keys `logreg`, `rf`, `extra_trees`, `hist_gb`, `catboost`, `xgboost`, `svm_rbf`; `run_benchmark(...) -> pd.DataFrame` with columns `model`, `threshold`, `f1_macro`, `afib_f1`, `afl_f1`, `roc_auc`, `pr_auc`, `balanced_accuracy`, `brier`, `ece`; writes `reports/metrics/classical.csv`.

- [ ] **Step 1: Write failing tests** — `test_threshold_selected_on_val_only` (patch `select_threshold` and assert y_true passed equals validation labels), `test_metrics_keys_present`, `test_no_test_labels_in_threshold`.
- [ ] **Step 2: Run the tests; expect FAIL.**
- [ ] **Step 3: Implement the benchmark** with fixed hyperparameters, frozen train-fitted scaling, `select_threshold` on val, `evaluate_predictions` on test, ECE from `ecgdet.reliability`.
- [ ] **Step 4: Run tests; expect PASS. Run the script on real data; expect 7 model rows.**
- [ ] **Step 5: Commit** `git commit -m "feat(chapman): classical benchmark"`.

### Task 4: Neural benchmark

**Files:**
- Create: `chapman_unified/src/neural_inputs.py`
- Create: `chapman_unified/scripts/benchmark_neural.py`
- Create: `chapman_unified/tests/test_neural_benchmark.py`

**Interfaces:**
- Consumes: Task 2 `bundle.npz`.
- Produces: `make_inputs(bundle, idx, family) -> tuple[torch.Tensor, ...]` returning exactly the tensors each model's `forward` expects; `NEURAL_FACTORIES` with keys `cnn1d`, `resnet1d`, `two_stream_tcn`, `hybrid`, `modular`, `ssl_frozen`, `ssl_linear`, `ssl_finetune`.

- [ ] **Step 1: Write failing tests** — `test_cnn_input_shape`, `test_hybrid_gets_rr20_and_expert`, `test_modular_gets_rr40_residual_mask`, `test_tcn_loss_without_atrial_target_is_finite`, `test_ssl_variants_retrain_on_new_train_only`.
- [ ] **Step 2: Run the tests; expect FAIL.**
- [ ] **Step 3: Implement `neural_inputs.py`** with exact shapes: `cnn1d/resnet1d/tcn` → `(B,12,2500)`; `hybrid` → `(B,12,2500), (B,20), (B,67)`; `modular` → `(B,12,2500), (B,12,2500), (B,40), (B,12)`. Implement the benchmark loop: 8–20 epochs, Adam 1e-3, batch 64, best-val state, threshold on val, test metrics once.
- [ ] **Step 4: Run tests; expect PASS. Run the script; expect 8 model rows.**
- [ ] **Step 5: Commit** `git commit -m "feat(chapman): neural benchmark"`.

### Task 5: Comparison, winner selection, standalone runner

**Files:**
- Create: `chapman_unified/scripts/compare.py`
- Create: `chapman_unified/configs/winner.yaml`
- Create: `chapman_unified/scripts/run_winner.py`
- Create: `chapman_unified/tests/test_winner.py`
- Create: `chapman_unified/reports/comparison.md` (generated)

**Interfaces:**
- Consumes: Tasks 3 & 4 metric CSVs and per-model prediction files.
- Produces: `select_winner(classical_csv, neural_csv) -> dict` (highest val macro-F1, AFIB-F1 tie-break); `bootstrap_vs_baseline(winner_preds, baseline_preds, n=1000, seed=42) -> dict`; `run_winner.py --config configs/winner.yaml` reproducing test metrics from saved artifacts.

- [ ] **Step 1: Write failing tests** — `test_winner_selected_on_val_not_test`, `test_bootstrap_ci_contains_mean`, `test_runner_reproduces_saved_threshold`.
- [ ] **Step 2: Run tests; expect FAIL.**
- [ ] **Step 3: Implement `compare.py`, `winner.yaml`, `run_winner.py`** — winner config stores model path, ordered feature names, preprocessing stats hash, threshold, seed; runner refuses to proceed if any hash mismatches.
- [ ] **Step 4: Run tests; expect PASS. Run `python chapman_unified/scripts/compare.py` to generate the ranked report.**
- [ ] **Step 5: Commit** `git commit -m "feat(chapman): unified winner runner and comparison report"`.

## Self-review

- Spec coverage: dataset, balance, split, all models, protocol, winner, runner — mapped to Tasks 1–5.
- Types consistent: `bundle.npz` keys and model input shapes are pinned in Tasks 2 and 4.
- Review Focus: each of the 5 risks has a test in its owning task.
- Proportion: plan shorter than the implementation it describes; no full code bodies included.
