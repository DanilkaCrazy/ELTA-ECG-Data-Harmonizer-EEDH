"""Stage Chapman Task 5 — winner selection and frozen runner (TDD)."""
import pathlib
import sys

import numpy as np
import pandas as pd
import yaml

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import compare  # noqa: E402
import run_winner  # noqa: E402


def test_winner_selected_on_val_not_test(tmp_path):
    c = pd.DataFrame([
        {"model": "A", "val_f1_macro": 0.50, "val_afib_f1": 0.40, "f1_macro": 0.70},
        {"model": "B", "val_f1_macro": 0.55, "val_afib_f1": 0.38, "f1_macro": 0.60},
    ])
    c.to_csv(tmp_path / "classical.csv", index=False)
    pd.DataFrame(columns=c.columns).to_csv(tmp_path / "neural.csv", index=False)
    w = compare.select_winner(tmp_path / "classical.csv", tmp_path / "neural.csv")
    assert w["model"] == "B"
    assert w["f1_macro"] == 0.60


def test_bootstrap_ci_contains_mean():
    keys = np.array(["a", "b", "c", "d"])
    y = np.array([1, 0, 1, 0])
    winner = {"y": y, "p": np.array([0.9, 0.1, 0.8, 0.2]), "t": 0.5, "keys": keys}
    baseline = {"y": y, "p": np.array([0.4, 0.6, 0.4, 0.6]), "t": 0.5, "keys": keys}
    r = compare.bootstrap_vs_baseline(winner, baseline, n=50, seed=42)
    assert r["lo"] <= r["mean"] <= r["hi"]
    assert r["mean"] > 0


def test_runner_reproduces_saved_threshold(tmp_path):
    import hashlib
    real_bundle = ROOT / "data" / "bundle" / "bundle.npz"
    features = ["f1", "f2"]
    cfg = tmp_path / "winner.yaml"
    cfg.write_text(yaml.safe_dump({
        "model": "logreg", "threshold": 0.42, "seed": 42,
        "bundle": str(real_bundle), "features": features,
        "bundle_sha256": run_winner.sha256(real_bundle),
        "features_sha256": hashlib.sha256("\n".join(features).encode()).hexdigest(),
    }), encoding="utf-8")
    r = run_winner.verify_frozen(cfg)
    assert r["threshold"] == 0.42
    assert r["seed"] == 42
    assert r["bundle_hash_matches"] is True
