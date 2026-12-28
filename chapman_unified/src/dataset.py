"""Balanced Chapman-only AFIB/AFL dataset builder.

Reads PhysioNet `ecg-arrhythmia/1.0.0` WFDB headers, keeps unambiguous AFIB and
AFL records, subsamples the majority class to the minority count, and writes a
deterministic 60/20/20 record-level split.

Chapman has no true patient id: splitting and bootstrap are RECORD-level and
must be reported as such.
"""
from __future__ import annotations

import hashlib
import json
import pathlib
import re
import sys
from typing import Callable

import numpy as np
import pandas as pd

REPO_SRC = pathlib.Path(__file__).resolve().parents[2] / "src"
if str(REPO_SRC) not in sys.path:
    sys.path.insert(0, str(REPO_SRC))
from ecgdet.split_integrity import assert_no_leakage  # noqa: E402

__all__ = ["load_labels", "build_balanced_dataset", "AFIB_CODE", "AFL_CODE"]

AFIB_CODE, AFL_CODE = "164889003", "164890007"
LEADS, NSAMP = 12, 5000


def load_labels(header_path: pathlib.Path) -> dict:
    """Parse all SNOMED codes from a WFDB ``#Dx`` line without guessing."""
    p = pathlib.Path(header_path)
    txt = p.read_text(encoding="utf-8", errors="replace")
    dx = ""
    for line in txt.splitlines():
        if line.strip().startswith("#Dx"):
            dx = line.split(":", 1)[1] if ":" in line else ""
            break
    codes = re.findall(r"\d{6,9}", dx)
    has_afib, has_afl = AFIB_CODE in codes, AFL_CODE in codes
    if has_afib and has_afl:
        label, status = None, "AMBIGUOUS"
    elif has_afib:
        label, status = 1, "OK"
    elif has_afl:
        label, status = 0, "OK"
    elif codes:
        label, status = None, "OTHER"
    else:
        label, status = None, "UNKNOWN"
    return {"codes": codes, "label": label, "status": status, "record_id": p.stem}


def _wfdb_loader(path: pathlib.Path) -> np.ndarray:
    import wfdb
    rec = wfdb.rdrecord(str(path.with_suffix("")))
    sig = np.asarray(rec.p_signal, dtype=np.float32)
    if sig.shape[0] != len(rec.sig_name) and sig.shape[1] == len(rec.sig_name):
        sig = sig.T
    out = np.zeros((LEADS, NSAMP), dtype=np.float32)
    n = min(sig.shape[0], LEADS)
    m = min(sig.shape[1], NSAMP)
    out[:n, :m] = sig[:n, :m]
    return np.nan_to_num(out)


def build_balanced_dataset(raw_root: pathlib.Path, out_dir: Path | str,
                           seed: int = 42,
                           signal_loader: Callable[[pathlib.Path], np.ndarray] | None = None,
                           ) -> dict:
    """Build the balanced dataset; return a JSON-serialisable stats dict."""
    raw_root, out_dir = pathlib.Path(raw_root), pathlib.Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    loader = signal_loader or _wfdb_loader
    rng = np.random.default_rng(seed)

    groups: dict[int, list[tuple[str, pathlib.Path, dict]]] = {0: [], 1: []}
    excluded = {"AMBIGUOUS": 0, "OTHER": 0, "UNKNOWN": 0}
    for h in sorted(raw_root.rglob("*.hea")):
        info = load_labels(h)
        if info["label"] is None:
            excluded[info["status"]] = excluded.get(info["status"], 0) + 1
            continue
        groups[info["label"]].append((info["record_id"], h, info))

    n_each = min(len(groups[0]), len(groups[1]))
    if n_each < 2:
        raise RuntimeError(f"not enough AFIB/AFL records: {len(groups[1])}/{len(groups[0])}")
    chosen = []
    for label in (1, 0):
        idx = rng.choice(len(groups[label]), size=n_each, replace=False)
        chosen.extend(groups[label][int(i)] for i in idx)
    rng.shuffle(chosen)

    X = np.lib.format.open_memmap(out_dir / "X.npy", mode="w+", dtype=np.float32,
                                  shape=(len(chosen), LEADS, NSAMP))
    meta_rows, split_rows, y = [], [], []
    for k, (rid, h, info) in enumerate(chosen):
        sig = np.asarray(loader(h), dtype=np.float32)
        if sig.shape != (LEADS, NSAMP):
            raise ValueError(f"bad signal shape for {rid}: {sig.shape}")
        X[k] = sig
        digest = hashlib.md5(sig.tobytes()).hexdigest()
        meta_rows.append({"record_id": rid, "source": "chapman", "label": info["label"],
                          "diagnosis_codes": ",".join(info["codes"]),
                          "signal_hash": digest, "orig_path": str(h)})
        y.append(info["label"])
    X.flush()

    labels = np.asarray(y, dtype=int)
    split_name = np.empty(len(chosen), dtype=object)
    for lab in (0, 1):
        idx = np.where(labels == lab)[0]
        rng.shuffle(idx)
        n_val, n_test = max(1, int(0.2 * len(idx))), max(1, int(0.2 * len(idx)))
        split_name[idx[:n_val]] = "val"
        split_name[idx[n_val:n_val + n_test]] = "test"
        split_name[idx[n_val + n_test:]] = "train"
    for k, rid in enumerate(meta_rows):
        split_rows.append({"idx": k, "record_id": rid["record_id"], "split": split_name[k],
                           "label": int(labels[k]), "source": "chapman"})
    meta = pd.DataFrame(meta_rows)
    split = pd.DataFrame(split_rows)
    violations = assert_no_leakage(
        split, train_idx=np.where(split_name == "train")[0],
        val_idx=np.where(split_name == "val")[0],
        test_idx=np.where(split_name == "test")[0])
    if violations:
        raise RuntimeError("split leakage: " + "; ".join(violations))

    np.save(out_dir / "y.npy", labels)
    meta.to_csv(out_dir / "meta.csv", index=False)
    split.to_csv(out_dir / "split.csv", index=False)
    stats = {
        "n_records": int(len(chosen)), "n_afib": int((labels == 1).sum()),
        "n_afl": int((labels == 0).sum()), "seed": seed,
        "by_split": split.split.value_counts().to_dict(),
        "excluded": excluded, "split_level": "record (no true patient_id in Chapman)",
    }
    (out_dir / "stats.json").write_text(json.dumps(stats, indent=2), encoding="utf-8")
    return stats
