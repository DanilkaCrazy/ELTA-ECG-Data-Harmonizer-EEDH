"""Stage Chapman Task 2 — shared derived bundle (TDD)."""
import pathlib
import sys

import numpy as np
import pandas as pd

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "src"))
sys.path.insert(0, str(ROOT.parent / "src"))
from bundle import build_bundle, apply_per_lead_stats, fit_per_lead_stats  # noqa: E402
from dataset import build_balanced_dataset  # noqa: E402


def test_resample_is_antialiased():
    from ecgdet.dataset_harmonization import decimate_signal
    fs = 500.0
    t = np.arange(5000) / fs
    x = np.sin(2 * np.pi * 200 * t)
    naive, clean = x[::2], decimate_signal(x, fs, 250.0)
    from scipy.signal import butter, sosfiltfilt
    band = butter(4, [40, 60], btype="band", fs=250.0, output="sos")
    assert np.std(sosfiltfilt(band, clean)) < 0.1 * np.std(sosfiltfilt(band, naive))


def test_per_lead_stats_frozen_across_splits():
    rng = np.random.default_rng(0)
    x = rng.normal(0, 1, (10, 12, 100)).astype(np.float32)
    stats = fit_per_lead_stats(x, np.arange(6))
    before = {k: v.copy() for k, v in stats.items()}
    apply_per_lead_stats(x[:2], stats)
    apply_per_lead_stats(x[6:], stats)
    assert np.allclose(stats["median"], before["median"])
    assert np.allclose(stats["scale"], before["scale"])


def test_bundle_shapes_and_no_nan_rows(tmp_path):
    raw, data, out = tmp_path / "raw", tmp_path / "data", tmp_path / "bundle"
    t = np.arange(5000) / 500.0
    def loader(_p):
        sig = np.tile(0.1 * np.sin(2 * np.pi * 2 * t), (12, 1)).astype(np.float32)
        for p in np.arange(200, 4800, 500):
            sig[:, p:p + 20] += 1.0
        return sig
    for i in range(4):
        d = raw
        d.mkdir(parents=True, exist_ok=True)
        for name, dx in ((f"AFIB{i:03d}", "164889003"), (f"AFL{i:03d}", "164890007")):
            (d / f"{name}.hea").write_text(
                f"{name} 12 500 5000\n" + "".join(
                    f"{name}.mat 16+24 1000/mV 16 0 0 0 0 V1\n" for _ in range(12))
                + f"#Dx: {dx}\n", encoding="utf-8")
    build_balanced_dataset(raw, data, seed=42, signal_loader=loader)
    stats = build_bundle(data, out)
    z = np.load(out / "bundle.npz", allow_pickle=True)
    assert z["sig250"].shape == (8, 12, 2500)
    assert z["residual"].shape == (8, 12, 2500)
    assert z["rr20"].shape == (8, 20) and z["rr40"].shape == (8, 40)
    assert z["mask"].shape == (8, 12)
    assert z["expert"].shape[0] == 8
    assert z["features"].shape[0] == 8
    assert np.isfinite(z["features"]).all()
    assert len(z["names"]) == z["features"].shape[1]
    assert stats["n_features"] == z["features"].shape[1]
