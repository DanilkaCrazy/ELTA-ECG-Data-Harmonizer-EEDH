"""Shared derived bundle for the Chapman benchmark.

Produces ONCE: 250 Hz anti-aliased signals, RR sequences, QRST-cancelled
residual, lead mask, expert features and a classical feature matrix. Both the
classical and the neural benchmark consume the same bundle and the same split.
"""
from __future__ import annotations

import json
import pathlib
import sys
from typing import Any

import numpy as np
import pandas as pd
from joblib import Parallel, delayed

REPO_SRC = pathlib.Path(__file__).resolve().parents[2] / "src"
if str(REPO_SRC) not in sys.path:
    sys.path.insert(0, str(REPO_SRC))

from ecgdet.dataset_harmonization import decimate_signal  # noqa: E402
from ecgdet.atrial_signal_analysis import (  # noqa: E402
    multi_lead_qrs, spectral_atrial, temporal_atrial, multilead_coherence, _bandpass,
)
from ecgdet.atrial_residual import extract_atrial_residual  # noqa: E402
from ecgdet.lead_quality_audit import build_lead_mask  # noqa: E402
from ecgdet.expert_af_afl import extract_expert_features  # noqa: E402
from ecgdet.time_frequency import time_frequency_features  # noqa: E402
from ecgdet.organization import atrial_organization_features  # noqa: E402

__all__ = ["fit_per_lead_stats", "apply_per_lead_stats", "build_bundle"]

LEADS = ["I", "II", "III", "aVR", "aVL", "aVF"] + [f"V{i}" for i in range(1, 7)]
ATRIAL_LEADS = ("II", "V1")
METHODS = ("median", "adaptive")
FS = 500.0


def fit_per_lead_stats(x: np.ndarray, train_idx: np.ndarray) -> dict[str, np.ndarray]:
    """Per-lead median/scale computed ONLY on train records and time samples."""
    x = np.asarray(x, dtype=np.float64)
    sub = x[np.asarray(train_idx, dtype=int)]
    median = np.nanmedian(sub, axis=(0, 2))[None, :, None]
    q1, q3 = np.nanpercentile(sub, [25, 75], axis=(0, 2))
    scale = np.where((q3 - q1) > 1e-9, q3 - q1, 1.0)[None, :, None]
    return {"median": median.astype(np.float32), "scale": scale.astype(np.float32)}


def apply_per_lead_stats(x: np.ndarray, stats: dict[str, np.ndarray]) -> np.ndarray:
    """Apply frozen stats to ANY split; never mutate them."""
    out = (np.asarray(x, dtype=np.float32) - stats["median"]) / stats["scale"]
    return np.clip(np.nan_to_num(out), -20, 20).astype(np.float32)


def _atrial_peaks(resid: np.ndarray) -> np.ndarray:
    x = np.nan_to_num(resid)
    x = _bandpass(x, FS, 3, 12)
    if len(x) < 64:
        return np.array([], dtype=int)
    from scipy.signal import find_peaks
    peaks, _ = find_peaks(x, distance=max(1, int(FS / 12.0)),
                          prominence=max(float(np.std(x)) * 0.5, 1e-12))
    return peaks


def _one(sig: np.ndarray) -> tuple[dict[str, float], dict[str, np.ndarray]]:
    sig = np.asarray(sig, dtype=np.float32)
    peaks, qinfo = multi_lead_qrs(sig, FS, LEADS)
    rr = np.diff(peaks) / FS if len(peaks) >= 2 else np.array([0.8])
    rr = np.clip(rr, 0.1, 2.0)

    def pad(seq, n):
        out = np.zeros(n, dtype=np.float32)
        out[:min(n, len(seq))] = np.asarray(seq)[:n]
        return out

    neural = {
        "sig250": decimate_signal(sig, FS, 250.0)[:, :2500].astype(np.float32),
        "rr20": pad(rr, 20), "rr40": pad(rr, 40),
        "mask": build_lead_mask(sig, FS, LEADS).astype(np.float32),
    }

    out: dict[str, float] = {"n_qrs_peaks": float(len(peaks)),
                             "qrs_detection_confidence": float(qinfo.get("qrs_detection_confidence", 0))}
    expert = extract_expert_features(sig, FS)
    for k, v in sorted(expert.items()):
        out[f"expert_{k}"] = v

    residual_median = None
    for method in METHODS:
        r = extract_atrial_residual(sig, FS, LEADS, method=method, qrs_peaks=peaks)
        out[f"status_{method}"] = float(r["extraction_status"] == "ok")
        out[f"qrs_supp_{method}"] = float(r["qrs_suppression_quality"] or 0.0)
        if method == "median":
            residual_median = np.nan_to_num(r["residual"]).astype(np.float32)
        for lead in ATRIAL_LEADS:
            resid = np.nan_to_num(r["residual"][LEADS.index(lead)])
            prefix = f"{method}_{lead}_"
            for k, v in spectral_atrial(resid, FS).items():
                out[prefix + k] = v
            for k, v in temporal_atrial(resid, FS, _atrial_peaks(resid)).items():
                out[prefix + k] = v
    neural["residual"] = decimate_signal(residual_median, FS, 250.0)[:, :2500].astype(np.float32)

    coh = multilead_coherence(sig, FS, LEADS)
    for k, v in coh.items():
        out[f"coherence_{k}"] = v

    atrial_ii = np.nan_to_num(residual_median[LEADS.index("II")])
    for k, v in time_frequency_features(atrial_ii, FS).items():
        out[f"tf_{k}"] = v
    for k, v in atrial_organization_features(atrial_ii, FS).items():
        out[f"org_{k}"] = v
    return out, neural


def build_bundle(data_dir: pathlib.Path, out_dir: pathlib.Path,
                 n_jobs: int = 8) -> dict[str, Any]:
    """Compute the derived arrays and write ``bundle.npz``."""
    data_dir, out_dir = pathlib.Path(data_dir), pathlib.Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    meta = pd.read_csv(data_dir / "meta.csv")
    split = pd.read_csv(data_dir / "split.csv")
    X = np.load(data_dir / "X.npy", mmap_mode="r")
    processed = Parallel(n_jobs=n_jobs, batch_size=8, verbose=0)(
        delayed(_one)(np.asarray(X[i], dtype=np.float32)) for i in range(len(X))
    )
    names = list(sorted(processed[0][0].keys()))
    F = len(names)
    feats = np.asarray([[p[0][k] for k in names] for p in processed], dtype=np.float32)
    sig250 = np.asarray([p[1]["sig250"] for p in processed], dtype=np.float32)
    residual = np.asarray([p[1]["residual"] for p in processed], dtype=np.float32)
    rr20 = np.asarray([p[1]["rr20"] for p in processed], dtype=np.float32)
    rr40 = np.asarray([p[1]["rr40"] for p in processed], dtype=np.float32)
    mask = np.asarray([p[1]["mask"] for p in processed], dtype=np.float32)
    expert = np.asarray([[v for k, v in sorted(processed[i][0].items())
                          if k.startswith("expert_")] for i in range(len(X))], dtype=np.float32)

    train = np.where(split.split.to_numpy() == "train")[0]
    med = np.nanmedian(feats[train], axis=0)
    med = np.where(np.isfinite(med), med, 0.0)
    feats = np.where(np.isfinite(feats), feats, med).astype(np.float32)
    stats = fit_per_lead_stats(sig250, train)

    np.savez_compressed(
        out_dir / "bundle.npz", sig250=sig250, residual=residual, rr20=rr20, rr40=rr40,
        mask=mask, expert=expert, features=feats, names=np.asarray(names),
        prep_median=stats["median"], prep_scale=stats["scale"],
        record_id=meta.record_id.to_numpy(), label=meta.label.to_numpy(),
        split=split.split.to_numpy(),
    )
    result = {"n_records": int(len(X)), "n_features": int(F),
              "expert_features": int(expert.shape[1]),
              "preprocessing": "per-lead z-score fitted on Chapman train only"}
    (out_dir / "bundle_stats.json").write_text(
        json.dumps(result, indent=2), encoding="utf-8")
    return result
