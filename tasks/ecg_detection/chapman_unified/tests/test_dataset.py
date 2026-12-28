"""Stage Chapman Task 1 — balanced Chapman dataset builder (TDD)."""
import pathlib
import sys

import numpy as np
import pandas as pd

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "src"))
from dataset import build_balanced_dataset, load_labels  # noqa: E402


def _header(path: pathlib.Path, dx: str, name: str) -> pathlib.Path:
    path.mkdir(parents=True, exist_ok=True)
    p = path / f"{name}.hea"
    p.write_text(
        f"{name} 12 500 5000\n"
        + "".join(f"{name}.mat 16+24 1000/mV 16 0 0 0 0 V1\n" for _ in range(12))
        + f"#Dx: {dx}\n",
        encoding="utf-8",
    )
    return p


def test_load_labels_afib(tmp_path):
    p = _header(tmp_path, "164889003,59118001", "A01")
    r = load_labels(p)
    assert r["label"] == 1 and r["status"] == "OK"


def test_load_labels_afl(tmp_path):
    p = _header(tmp_path, "164890007", "F01")
    r = load_labels(p)
    assert r["label"] == 0 and r["status"] == "OK"


def test_load_labels_both_is_ambiguous(tmp_path):
    p = _header(tmp_path, "164889003,164890007", "M01")
    r = load_labels(p)
    assert r["label"] is None and r["status"] == "AMBIGUOUS"


def test_load_labels_twave_is_not_target(tmp_path):
    p = _header(tmp_path, "164934002", "T01")
    r = load_labels(p)
    assert r["label"] is None and r["status"] == "OTHER"


def test_balanced_counts_and_no_split_overlap(tmp_path):
    raw = tmp_path / "raw"
    out = tmp_path / "out"
    for i in range(4):
        _header(raw, "164889003", f"AFIB{i:03d}")
        _header(raw, "164890007", f"AFL{i:03d}")
    loader = lambda _p: np.zeros((12, 5000), dtype=np.float32)  # noqa: E731
    stats = build_balanced_dataset(raw, out, seed=42, signal_loader=loader)
    meta = pd.read_csv(out / "meta.csv")
    sp = pd.read_csv(out / "split.csv")
    assert int((meta.label == 1).sum()) == int((meta.label == 0).sum()) == 4
    assert np.load(out / "y.npy").shape == (8,)
    assert np.load(out / "X.npy").shape == (8, 12, 5000)
    train, val, test = (set(sp.loc[sp.split == s, "record_id"]) for s in ("train", "val", "test"))
    assert train.isdisjoint(val) and train.isdisjoint(test) and val.isdisjoint(test)
    assert stats["n_afib"] == 4 and stats["n_afl"] == 4
