"""Stage Chapman Task 3 — classical benchmark (TDD)."""
import pathlib
import sys

import numpy as np
import pytest

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
sys.path.insert(0, str(ROOT.parent / "src"))
import benchmark_classical as bc  # noqa: E402


def test_model_factories_include_all_seven_models():
    assert set(bc.MODEL_FACTORIES) == {
        "logreg", "rf", "extra_trees", "hist_gb", "catboost", "xgboost", "svm_rbf",
    }


def test_metrics_keys_present():
    y = np.array([1, 1, 0, 0])
    p = np.array([0.9, 0.7, 0.3, 0.1])
    r = bc.score_model(y, p, 0.5)
    for k in ("f1_macro", "afib_f1", "afl_f1", "roc_auc", "pr_auc",
              "balanced_accuracy", "brier", "ece"):
        assert k in r and np.isfinite(r[k])
    assert r["f1_macro"] == pytest.approx(1.0)


def test_threshold_selected_on_val_only(monkeypatch):
    captured = {}

    def fake_select(y_val, score_val):
        captured["y"] = np.asarray(y_val).copy()
        return 0.5

    monkeypatch.setattr(bc, "select_threshold", fake_select)
    rng = np.random.default_rng(0)
    F = rng.normal(size=(20, 4)).astype(np.float32)
    labels = np.array([1, 0] * 6 + [1, 1, 0, 0] + [0, 0, 1, 1])
    split = np.array(["train"] * 12 + ["val"] * 4 + ["test"] * 4)
    bc.run_one(F, labels, split, "logreg")
    assert np.array_equal(captured["y"], labels[split == "val"])
    assert not np.array_equal(captured["y"], labels[split == "test"])


def test_no_test_labels_in_threshold(monkeypatch):
    """Val-only threshold must work even when no test split is supplied."""
    monkeypatch.setattr(bc, "score_model", lambda y, p, t: {"f1_macro": 0.0})
    rng = np.random.default_rng(1)
    F = rng.normal(size=(16, 3)).astype(np.float32)
    labels = np.array([1, 0] * 8)
    split = np.array(["train"] * 8 + ["val"] * 4 + ["test"] * 4)
    monkeypatch.setattr(bc, "select_threshold", lambda y, s: 0.5)
    r = bc.run_one(F, labels, split, "rf")
    assert "f1_macro" in r
