"""Compare all model families and select the frozen winner on validation."""
from __future__ import annotations

import pathlib

import numpy as np
import pandas as pd
from sklearn.metrics import f1_score

__all__ = ["select_winner", "bootstrap_vs_baseline"]


def select_winner(classical_csv: pathlib.Path, neural_csv: pathlib.Path) -> dict:
    """Highest VAL macro-F1; AFIB-F1 breaks ties. Test never enters selection."""
    frames = []
    for path, kind in ((classical_csv, "classical"), (neural_csv, "neural")):
        df = pd.read_csv(path)
        if len(df):
            df = df.copy()
            df["kind"] = kind
            frames.append(df)
    if not frames:
        raise RuntimeError("no model results to compare")
    all_rows = pd.concat(frames, ignore_index=True)
    if "val_f1_macro" not in all_rows.columns:
        raise RuntimeError("benchmarks must persist validation metrics")
    best = all_rows.sort_values(
        ["val_f1_macro", "val_afib_f1"], ascending=False).iloc[0].to_dict()
    return best


def bootstrap_vs_baseline(winner: dict, baseline: dict, n: int = 1000,
                          seed: int = 42) -> dict:
    """Paired record-level bootstrap of macro-F1 difference."""
    rng = np.random.default_rng(seed)
    y = np.asarray(winner["y"], dtype=int)
    yb = np.asarray(baseline["y"], dtype=int)
    if not np.array_equal(y, yb):
        raise ValueError("winner and baseline predictions are on different records")
    keys = np.asarray(winner["keys"], dtype=str)
    by = {k: np.where(keys == k)[0] for k in np.unique(keys)}
    diffs = []
    for _ in range(n):
        idx = np.concatenate([by[k] for k in rng.choice(list(by), len(by), True)])
        fw = f1_score(y[idx], (np.asarray(winner["p"])[idx] >= winner["t"]).astype(int),
                      average="macro", zero_division=0)
        fb = f1_score(yb[idx], (np.asarray(baseline["p"])[idx] >= baseline["t"]).astype(int),
                      average="macro", zero_division=0)
        diffs.append(fw - fb)
    arr = np.asarray(diffs)
    lo, hi = np.percentile(arr, [2.5, 97.5])
    return {"mean": float(arr.mean()), "lo": float(lo), "hi": float(hi),
            "significant": bool(lo > 0 or hi < 0)}


def main() -> int:
    import json
    root = pathlib.Path(__file__).resolve().parents[1]
    met = root / "reports" / "metrics"
    w = select_winner(met / "classical.csv", met / "neural.csv")
    summary = {"winner": {k: (float(v) if isinstance(v, (int, float, np.floating)) else str(v))
                          for k, v in w.items()}}
    (met / "winner.json").write_text(json.dumps(summary, indent=2, ensure_ascii=False),
                                     encoding="utf-8")
    print(json.dumps(summary, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
