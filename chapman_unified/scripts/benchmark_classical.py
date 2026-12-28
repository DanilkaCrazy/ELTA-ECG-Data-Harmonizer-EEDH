"""Classical benchmark on the balanced Chapman dataset.

All models share the same train-fitted preprocessing, the same validation-only
threshold selection and the same one-shot test evaluation.
"""
from __future__ import annotations

import pathlib
import sys
from typing import Callable

import numpy as np
import pandas as pd
from sklearn.ensemble import ExtraTreesClassifier, HistGradientBoostingClassifier, RandomForestClassifier
from sklearn.linear_model import LogisticRegression
from sklearn.metrics import (average_precision_score, balanced_accuracy_score,
                             brier_score_loss, f1_score, precision_score,
                             recall_score, roc_auc_score)
from sklearn.svm import SVC

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "src"))
sys.path.insert(0, str(ROOT.parent / "src"))

from ecgdet.external_evaluation import select_threshold  # noqa: E402
from ecgdet.reliability import expected_calibration_error  # noqa: E402

try:
    from catboost import CatBoostClassifier
except ImportError:  # pragma: no cover
    CatBoostClassifier = None
try:
    from xgboost import XGBClassifier
except ImportError:  # pragma: no cover
    XGBClassifier = None

__all__ = ["MODEL_FACTORIES", "score_model", "run_one", "run_benchmark"]

MODEL_FACTORIES: dict[str, Callable] = {
    "logreg": lambda: LogisticRegression(max_iter=2000, class_weight="balanced", random_state=42),
    "rf": lambda: RandomForestClassifier(n_estimators=300, min_samples_leaf=3,
                                         class_weight="balanced_subsample",
                                         n_jobs=-1, random_state=42),
    "extra_trees": lambda: ExtraTreesClassifier(n_estimators=300, min_samples_leaf=3,
                                                class_weight="balanced_subsample",
                                                n_jobs=-1, random_state=42),
    "hist_gb": lambda: HistGradientBoostingClassifier(max_iter=150, learning_rate=0.08,
                                                      random_state=42),
    "catboost": lambda: CatBoostClassifier(iterations=250, depth=5, learning_rate=0.08,
                                           verbose=False, thread_count=-1, random_state=42),
    "xgboost": lambda: XGBClassifier(n_estimators=250, max_depth=4, learning_rate=0.08,
                                     eval_metric="logloss", n_jobs=-1, random_state=42),
    "svm_rbf": lambda: SVC(kernel="rbf", C=2.0, gamma="scale", probability=True,
                           class_weight="balanced", random_state=42),
}
if CatBoostClassifier is None:  # pragma: no cover
    MODEL_FACTORIES.pop("catboost", None)
if XGBClassifier is None:  # pragma: no cover
    MODEL_FACTORIES.pop("xgboost", None)


def score_model(y: np.ndarray, p: np.ndarray, threshold: float) -> dict:
    y = np.asarray(y, dtype=int)
    p = np.asarray(p, dtype=float)
    q = (p >= threshold).astype(int)
    both = len(np.unique(y)) == 2
    return {
        "f1_macro": float(f1_score(y, q, average="macro", zero_division=0)),
        "afib_f1": float(f1_score(y, q, pos_label=1, zero_division=0)),
        "afl_f1": float(f1_score(y, q, pos_label=0, zero_division=0)),
        "afib_recall": float(recall_score(y, q, pos_label=1, zero_division=0)),
        "afl_recall": float(recall_score(y, q, pos_label=0, zero_division=0)),
        "afib_precision": float(precision_score(y, q, pos_label=1, zero_division=0)),
        "afl_precision": float(precision_score(y, q, pos_label=0, zero_division=0)),
        "roc_auc": float(roc_auc_score(y, p)) if both else float("nan"),
        "pr_auc": float(average_precision_score(y, p)) if both else float("nan"),
        "balanced_accuracy": float(balanced_accuracy_score(y, q)),
        "brier": float(brier_score_loss(y, p)),
        "ece": float(expected_calibration_error(y, p)),
    }


def prep_features(F: np.ndarray, fit: np.ndarray):
    F = np.asarray(F, dtype=np.float64)
    med = np.nan_to_num(np.nanmedian(F[fit], axis=0))
    X = np.where(np.isnan(F), med, F)
    q1, q3 = np.percentile(X[fit], [25, 75], axis=0)
    sc = np.where((q3 - q1) > 1e-9, q3 - q1, 1.0)
    return np.clip((X - np.median(X[fit], axis=0)) / sc, -20, 20).astype(np.float32)


def run_one(F: np.ndarray, labels: np.ndarray, split: np.ndarray, name: str,
            fixed_threshold: float | None = None) -> dict:
    fit = np.where(split == "train")[0]
    val = np.where(split == "val")[0]
    test = np.where(split == "test")[0]
    X = prep_features(F, fit)
    model = MODEL_FACTORIES[name]().fit(X[fit], labels[fit])
    sv = model.predict_proba(X[val])[:, 1]
    thr = float(fixed_threshold) if fixed_threshold is not None else float(
        select_threshold(labels[val], sv))
    p = model.predict_proba(X[test])[:, 1]
    val_pred = (sv >= thr).astype(int)
    val_f1 = float(f1_score(labels[val], val_pred, average="macro", zero_division=0))
    val_afib = float(f1_score(labels[val], val_pred, pos_label=1, zero_division=0))
    return {"model": name, "threshold": thr, "val_f1_macro": val_f1,
            "val_afib_f1": val_afib, **score_model(labels[test], p, thr),
            "_pred": {"record_id": test.astype(str), "y": labels[test], "p": p, "t": thr}}


def run_benchmark(bundle_path: pathlib.Path, out_dir: pathlib.Path) -> pd.DataFrame:
    z = np.load(bundle_path, allow_pickle=True)
    F, labels, split = z["features"], z["label"], z["split"]
    rows = []
    out_dir.mkdir(parents=True, exist_ok=True)
    for name in MODEL_FACTORIES:
        row = run_one(F, labels, split, name)
        pred = row.pop("_pred")
        pd.DataFrame(pred).to_csv(out_dir / f"pred_{name}.csv", index=False)
        rows.append(row)
        print(name, "done", flush=True)
    df = pd.DataFrame(rows)
    out_dir.mkdir(parents=True, exist_ok=True)
    df.to_csv(out_dir / "classical.csv", index=False)
    return df


if __name__ == "__main__":
    run_benchmark(ROOT / "data" / "bundle" / "bundle.npz", ROOT / "reports" / "metrics")
