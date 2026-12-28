"""Generate the final Chapman comparison report and winner YAML."""
from __future__ import annotations

import json
import pathlib

import numpy as np
import pandas as pd
import yaml

ROOT = pathlib.Path(__file__).resolve().parents[1]
MET = ROOT / "reports" / "metrics"


def load_pred(name: str) -> dict:
    p = pd.read_csv(MET / f"pred_{name}.csv")
    return {"y": p.y.to_numpy(), "p": p.p.to_numpy(), "t": float(p.t.iloc[0]),
            "keys": p.record_id.astype(str).to_numpy()}


def main() -> int:
    from compare import select_winner, bootstrap_vs_baseline
    c = pd.read_csv(MET / "classical.csv")
    n = pd.read_csv(MET / "neural.csv")
    all_df = pd.concat([c.assign(kind="classical"), n.assign(kind="neural")],
                       ignore_index=True)
    w = select_winner(MET / "classical.csv", MET / "neural.csv")
    boot = None
    try:
        baseline = ("rf" if str(w["model"]) == "logreg" else "logreg") \
            if w["kind"] == "classical" else \
            ("resnet1d" if str(w["model"]) == "cnn1d" else "cnn1d")
        boot = bootstrap_vs_baseline(load_pred(str(w["model"])), load_pred(baseline),
                                     n=1000, seed=42)
    except Exception as exc:  # pragma: no cover
        boot = {"error": str(exc)}

    import hashlib
    bundle_path = ROOT / "data" / "bundle" / "bundle.npz"
    feat_names = [str(x) for x in np.load(bundle_path, allow_pickle=True)["names"]]
    feat_hash = hashlib.sha256("\n".join(feat_names).encode("utf-8")).hexdigest()
    h = hashlib.sha256()
    with open(bundle_path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    cfg = {
        "model": str(w["model"]), "kind": str(w["kind"]),
        "threshold": float(w["threshold"]), "seed": 42,
        "bundle": str(bundle_path), "bundle_sha256": h.hexdigest(),
        "features": feat_names, "features_sha256": feat_hash,
        "selection": "highest validation macro-F1, AFIB-F1 tie-break",
    }
    (ROOT / "configs").mkdir(exist_ok=True)
    (ROOT / "configs" / "winner.yaml").write_text(
        yaml.safe_dump(cfg, sort_keys=False, allow_unicode=True), encoding="utf-8")

    lines = [
        "# Chapman-only AFIB/AFL — unified benchmark",
        "",
        "Данные: Chapman `ecg-arrhythmia/1.0.0`, сбалансированно 1780 AFIB + 1780 AFL, ",
        "seed 42, split record-level 60/20/20 (настоящего patient_id у Chapman нет). ",
        "Порог каждой модели выбран на validation; test оценивается один раз.",
        "",
        "| Модель | Kind | Val F1 | Test F1 | AFIB-F1 | AFL-F1 | ROC-AUC | Brier | ECE |",
        "|---|---|---:|---:|---:|---:|---:|---:|---:|",
    ]
    for _, r in all_df.sort_values("val_f1_macro", ascending=False).iterrows():
        lines.append(f"| {r['model']} | {r['kind']} | {r['val_f1_macro']:.3f} | "
                     f"{r['f1_macro']:.3f} | {r['afib_f1']:.3f} | {r['afl_f1']:.3f} | "
                     f"{r['roc_auc']:.3f} | {r['brier']:.3f} | {r['ece']:.3f} |")
    lines += ["", f"**Победитель (по validation): {w['model']} ({w['kind']})**."]
    if boot and "mean" in boot:
        lines.append(f"Бутстреп против baseline: ΔF1 {boot['mean']:+.4f}, "
                     f"95% CI [{boot['lo']:+.4f}; {boot['hi']:+.4f}].")
    lines += ["", "## Ограничения", "",
              "- Сравнение на одном источнике; переносимость на другие датасеты не проверялась.",
              "- Нейросети обучались на 250 Гц с антиалиасингом, классические модели — "
              "на признаках из сигналов 500 Гц.",
              "- AFIB-F1 остаётся ниже AFL-F1 у большинства моделей — классы разделяются несимметрично.",
              ""]
    (ROOT / "reports").mkdir(exist_ok=True)
    (ROOT / "reports" / "comparison.md").write_text("\n".join(lines), encoding="utf-8")
    print("\n".join(lines[:8]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
