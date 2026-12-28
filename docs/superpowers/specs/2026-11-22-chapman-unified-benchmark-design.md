# Chapman-only AFIB/AFL unified benchmark — design

Date: 2026-11-22

## Intent

Run one clean, self-contained comparison of every classical and neural model
already implemented in this repository on a SINGLE source — Chapman
(`ecg-arrhythmia/1.0.0`) — with a strictly balanced AFIB/AFL binary task. Then
unify the winner into one reproducible config + runner. The purpose is to get
an honest answer to "which architecture actually separates AFIB from AFL"
without the label-provenance and multi-source domain-shift problems that
dominated the earlier multi-dataset stages.

## Location

New directory inside the EXISTING git repository:

```
<repo>/chapman_unified/
    configs/
    data/            # derived, gitignored manifests/arrays
    src/             # thin adapters; reuse ../src/ecgdet modules, no duplication
    scripts/         # build_dataset.py, extract_features.py, benchmark_*.py, run_winner.py
    experiments/     # per-model artifacts
    reports/         # comparison.md, metrics/*.json|csv
```

Raw signals are READ-ONLY from the user-supplied path:

```
D:\ИТМО\Разработка нейросетевого алгоритма детекции и классификации нарушений ритма сердца\
ECG_detection_1\ECG_detection\data\raw\chapman\physionet.org\files\ecg-arrhythmia\1.0.0\
WFDBRecords\**\*.hea + *.mat
```

That directory has 45 152 `.hea`/`.mat` pairs. `ECG_detection_1` has no `.git`;
all new code and reports are committed in the old repository.

## Goals

1. Build a balanced Chapman-only dataset: AFIB = 1, AFL = 0, equal class counts.
2. Fixed, documented record-level split 60/20/20 (train/val/test), seed 42.
3. Evaluate ALL relevant model families on exactly the same split/protocol.
4. Produce a ranked comparison table with uncertainty, identify the winner.
5. Unify the winner into `configs/winner.yaml` + `scripts/run_winner.py`.

## Non-goals / anti-goals

- No other ECG source (PTB-XL, CPSC, etc.) in this experiment.
- No new architecture invention; reuse what exists in `src/ecgdet`.
- No threshold or feature tuning on the test split.
- No claim of patient-independent validation: Chapman has no real patient id,
  so splitting and bootstrap are record-level and labelled as such.
- No reuse of the historical 0.66 figures as "current best" — those came from
  data later found to contain invalid labels.

## Constraints and decisions (agent's calls)

- **Label rule:** parse `#Dx`; `164889003` → AFIB, `164890007` → AFL. Records
  with both codes are excluded as ambiguous; `164934002` (T-wave change) is
  NOT a target code. This matches `config.LABEL_MAPPING_VERSION = 1.1`.
- **Balancing:** minority class is AFIB (~1777). Randomly subsample AFL to the
  same count with `numpy.random.default_rng(42)`; expect ~3554 records.
- **Splitting:** stratified by label on record id (surrogate patient key),
  shuffled with seed 42; 60% train / 20% val / 20% test. Document the
  record-level limitation in every report.
- **Signal handling:** WFDB `p_signal` is sample-major and already in physical
  units — transpose to (leads, samples) but never apply `adc_gain` twice.
  Per-lead z-score parameters are fitted on TRAIN records only.
- **Features (classical):** reuse `expert_af_afl`, `atrial_residual`,
  `time_frequency`, `organization` from `../src/ecgdet` — compute at the
  original 500 Hz / 5000 samples.
- **Signals (neural):** anti-alias decimate 500 → 250 Hz (`resample_poly`)
  to keep CPU training tractable; document that the neural comparison is at
  250 Hz while classical models use 500 Hz-derived features.
- **Threshold:** chosen once per model by macro-F1 on validation only; frozen
  for test. Metrics computed once on test.
- **Models (full run):**
  - Classical: LogisticRegression, RandomForest, ExtraTrees,
    HistGradientBoosting, CatBoost, XGBoost, SVM-RBF.
  - Neural: CNN1D, ResNet1D, TwoStreamTCN, HybridAFAFL, ModularECGNet,
    local SSL encoder (frozen + linear probe + fine-tune).
- **Training budget:** neural models 8–20 epochs, batch 64, Adam 1e-3,
  early stop on val loss, best-val state restored; fixed in a config file.
- **Uncertainty:** paired record-level cluster bootstrap (1000 resamples) for
  the top model vs baseline; report 95% CI.
- **Metrics:** macro-F1, AFIB-F1, AFL-F1, per-class precision/recall,
  balanced accuracy, ROC-AUC, PR-AUC, Brier, ECE.
- **Artifacts:** per model config, metrics.json, predictions.csv, model file;
  final `comparison.md` with ranked table and winner config.

## Approaches considered

1. Full run of every model (chosen by the user) — most complete, longest.
2. Two-stage screening then full top-3 — faster, but not "all algorithms".
3. Classical + 2 CNN only — fast, incomplete.

## Builder-check resolutions (agent's calls, 2026-11-22)

An independent builder-review raised six questions. All were resolved without
changing the goal or scope; these are MY calls, not user-approved choices:

1. **Auxiliary inputs for multi-input nets.** Produce ONE shared derived bundle
   per record from the 250 Hz signal: RR sequence via `multi_lead_qrs`,
   QRST-cancelled residual via `extract_atrial_residual(..., qrs_peaks=peaks)`,
   availability mask via `build_lead_mask`, and expert features (67) via
   `expert_af_afl` computed at the original 500 Hz. `TwoStreamTCN` uses
   `multitask_loss(..., atrial_true=None)` (no supervised atrial term on real
   data — documented limitation), `HybridAFAFL` gets rr_len=20 + expert 67,
   `ModularECGNet` gets rr_len=40 + residual + mask. Losses: plain BCE for
   CNN1D/ResNet1D, `FocalLoss1D` for Hybrid, `modular_loss` for Modular.
2. **SSL encoder.** Do NOT reuse the old 1250-sample checkpoint (shape mismatch
   and possible leakage from the old split). Retrain the local SSL encoder on
   the NEW train split only at 2500 samples, then score all three variants
   (frozen/linear probe/fine-tune). Report that this is local SSL, not ECG-FM.
3. **Winner and bootstrap baseline.** Winner = highest validation macro-F1,
   AFIB-F1 as tie-break; test is evaluated ONCE for the frozen winner. This
   honours the standing rule "never select on test". Bootstrap compares the
   winner against LogisticRegression as the simple baseline.
4. **Winner runner.** `run_winner.py` is standalone from raw `.hea`/`.mat`:
   it loads the frozen derived arrays/model/threshold + train-fitted
   preprocessing stats and reproduces the test metrics; no re-tuning.
5. **Classical feature matrix.** Reuse the already-validated extraction path:
   expert 67 (`features_advanced_expert`) + atrial residual 431 + TF /
   organization 16, computed on this balanced Chapman subset, concatenated
   into one vector; NaNs imputed with TRAIN medians only. Document the exact
   feature count in the report.
6. **Hyperparameters.** Fixed defaults for all classical models, no search,
   so the cross-family comparison is fair and reproducible. SVM may use a
   bounded row subsample purely for runtime, documented in its config.

## What is left to the builder (agent)

Exact epoch counts per neural model (8–20), per-model experiment folder names,
and report formatting. None of these change what is built.
