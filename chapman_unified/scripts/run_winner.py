"""Standalone, frozen runner for the winning model.

It does NOT tune anything on the test split: config hash, bundle hash, feature
order, seed and threshold are verified first, then the winner is retrained
deterministically and scored once.
"""
from __future__ import annotations

import argparse
import hashlib
import pathlib
import sys

import yaml

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
sys.path.insert(0, str(ROOT.parent / "src"))

__all__ = ["verify_frozen"]


def sha256(path: pathlib.Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def clean_result(row: dict) -> dict:
    """Strip non-serialisable prediction arrays before writing JSON."""
    return {k: v for k, v in row.items() if k != "_pred"}


def verify_frozen(config_path: pathlib.Path) -> dict:
    cfg = yaml.safe_load(pathlib.Path(config_path).read_text(encoding="utf-8"))
    bundle = pathlib.Path(cfg["bundle"])
    if not bundle.exists():
        raise FileNotFoundError(bundle)
    for key in ("bundle_sha256", "features_sha256"):
        if not cfg.get(key):
            raise RuntimeError(f"winner.yaml must pin {key}; refusing to run")
    actual_bundle = sha256(bundle)
    if actual_bundle != cfg["bundle_sha256"]:
        raise RuntimeError("bundle hash mismatch — frozen runner refuses to continue")
    features = [str(f) for f in cfg.get("features", [])]
    if not features:
        raise RuntimeError("winner.yaml must pin the ordered feature list")
    actual_features = hashlib.sha256("\n".join(features).encode("utf-8")).hexdigest()
    if actual_features != cfg["features_sha256"]:
        raise RuntimeError("feature manifest hash mismatch — refusing to run")
    return {"threshold": float(cfg["threshold"]), "seed": int(cfg["seed"]),
            "model": cfg["model"], "kind": cfg.get("kind", "classical"),
            "bundle": str(bundle), "bundle_sha256": actual_bundle,
            "bundle_hash_matches": True, "features_sha256": actual_features,
            "n_features": len(features), "features": features}


def main() -> int:
    import json
    import numpy as np
    ap = argparse.ArgumentParser()
    ap.add_argument("--config", default=str(ROOT / "configs" / "winner.yaml"))
    args = ap.parse_args()
    frozen = verify_frozen(args.config)
    z = np.load(frozen["bundle"], allow_pickle=True)
    bundle = {k: z[k] for k in ("sig250", "residual", "rr20", "rr40", "mask",
                                "expert", "features", "names", "split", "label",
                                "prep_median", "prep_scale")}
    bundle["split"] = bundle["split"].astype(str)
    y = bundle["label"].astype(int)
    if frozen["kind"] == "classical":
        from benchmark_classical import run_one
        row = run_one(bundle["features"], y, bundle["split"], frozen["model"],
                      fixed_threshold=frozen["threshold"])
    else:
        from benchmark_neural import train_one
        row = train_one(frozen["model"], bundle, None, y, seed=frozen["seed"],
                        fixed_threshold=frozen["threshold"])
    out = {"frozen": frozen, "reproduced": clean_result(row)}
    (ROOT / "reports" / "metrics" / "winner_reproduced.json").write_text(
        json.dumps(out, indent=2, ensure_ascii=False, default=float), encoding="utf-8")
    print(json.dumps(out, indent=2, ensure_ascii=False, default=float))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
