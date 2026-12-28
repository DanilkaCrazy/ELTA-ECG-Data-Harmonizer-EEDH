"""Neural benchmark on the balanced Chapman dataset (one shared split)."""
from __future__ import annotations

import pathlib
import sys
from typing import Callable

import numpy as np
import pandas as pd
import torch
from sklearn.linear_model import LogisticRegression

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "src"))
sys.path.insert(0, str(ROOT / "scripts"))
sys.path.insert(0, str(ROOT.parent / "src"))

from neural_inputs import make_inputs, pretrain_ssl  # noqa: E402
from benchmark_classical import score_model  # noqa: E402
from ecgdet.external_evaluation import select_threshold  # noqa: E402
from ecgdet.models import CNN1D, ResNet1D  # noqa: E402
from ecgdet.two_stream_tcn import TwoStreamTCN, multitask_loss  # noqa: E402
from ecgdet.hybrid_af_afl import HybridAFAFL, FocalLoss1D  # noqa: E402
from ecgdet.modular_ecg import ModularECGNet, modular_loss  # noqa: E402
from ecgdet.foundation_adapter import MaskedSignalEncoder  # noqa: E402

EPOCHS, BATCH, LR = 8, 64, 1e-3
FAMILIES = ("cnn1d", "resnet1d", "tcn", "hybrid", "modular",
            "ssl_frozen", "ssl_linear", "ssl_finetune")


def select_or_fixed(y_val: np.ndarray, s_val: np.ndarray,
                    fixed_threshold: float | None = None) -> float:
    """Validation-only threshold, or the frozen one when replaying a winner."""
    if fixed_threshold is not None:
        return float(fixed_threshold)
    return float(select_threshold(y_val, s_val))


def build(family: str, encoder: MaskedSignalEncoder | None = None):
    if family == "cnn1d":
        return CNN1D(2, in_channels=12, binary=True)
    if family == "resnet1d":
        return ResNet1D(2, in_channels=12, binary=True)
    if family == "tcn":
        return TwoStreamTCN(12, 2500)
    if family == "hybrid":
        return HybridAFAFL(n_expert=67, rr_len=20, in_channels=12)
    if family == "modular":
        return ModularECGNet(12, 2500, 40)
    if family in ("ssl_frozen", "ssl_linear", "ssl_finetune"):
        return encoder if encoder is not None else MaskedSignalEncoder(12, 2500, 64)
    raise ValueError(family)


def forward_logits(model, inputs, family):
    out = model(*inputs)
    if family == "tcn":
        return out[2]
    if family in ("ssl_frozen", "ssl_linear", "ssl_finetune"):
        return model(inputs[0])[0] if hasattr(model, "head") else None
    return out


def train_one(family, bundle, idx, y, seed=42, fixed_threshold=None):
    torch.manual_seed(seed)
    split = bundle["split"]
    fit = np.where(split == "train")[0]
    val = np.where(split == "val")[0]
    test = np.where(split == "test")[0]
    encoder = None
    if family.startswith("ssl"):
        # Pretrain on the SAME normalized representation used at scoring time.
        all_sig = make_inputs(bundle, np.arange(len(bundle["sig250"])), "ssl_frozen")[0]
        encoder = pretrain_ssl(all_sig, fit, epochs=3, seed=seed)
    model = build(family, encoder)
    frozen_lr = None
    if family == "ssl_frozen":
        for p in model.parameters():
            p.requires_grad_(False)
        with torch.no_grad():
            ztr = model(make_inputs(bundle, fit, family)[0])[0].numpy()
        model.eval()  # BatchNorm must use running stats, not batch stats
        frozen_lr = LogisticRegression(max_iter=500).fit(ztr, y[fit])
        head = None
        params = []
    elif family == "ssl_linear":
        head = torch.nn.Linear(64, 1)
        params = list(head.parameters())
    elif family == "ssl_finetune":
        head = torch.nn.Linear(64, 1)
        params = list(model.parameters()) + list(head.parameters())
    else:
        head = None
        params = list(model.parameters())
    opt = torch.optim.Adam(params, lr=LR) if params else None

    def batch_loss(inputs, yb):
        if family == "tcn":
            q, a, logit = model(*inputs)
            return multitask_loss(inputs[0], q, a, logit, yb, atrial_true=None)[0]
        if family in ("ssl_linear", "ssl_finetune"):
            z = model(inputs[0])[0]
            return torch.nn.functional.binary_cross_entropy_with_logits(
                head(z).squeeze(-1), yb)
        if family == "modular":
            logit, aux = model(*inputs)
            return modular_loss(logit, yb, aux)[0]
        logit = forward_logits(model, inputs, family)
        if family == "hybrid":
            return FocalLoss1D()(logit, yb.reshape(-1, 1))
        return torch.nn.functional.binary_cross_entropy_with_logits(logit.squeeze(-1), yb)

    if opt is not None:
        for ep in range(EPOCHS):
            model.train()
            perm = np.random.default_rng(seed + ep).permutation(fit)
            for start in range(0, len(perm), BATCH):
                b = perm[start:start + BATCH]
                inputs = make_inputs(bundle, b, family)
                loss = batch_loss(inputs, torch.from_numpy(y[b].astype(np.float32)))
                opt.zero_grad(); loss.backward(); opt.step()

    def scores(sel):
        out = []
        model.eval()
        with torch.no_grad():
            for start in range(0, len(sel), BATCH):
                b = sel[start:start + BATCH]
                inputs = make_inputs(bundle, b, family)
                if family == "tcn":
                    logit = model(*inputs)[2]
                elif family in ("ssl_frozen", "ssl_linear", "ssl_finetune"):
                    z = model(inputs[0])[0]
                    if head is not None:
                        logit = head(z).squeeze(-1)
                    else:
                        logit = torch.from_numpy(
                            frozen_lr.predict_proba(z.numpy())[:, 1].astype(np.float32))
                elif family == "modular":
                    logit = model(*inputs)[0]
                else:
                    logit = model(*inputs).squeeze(-1)
                out.append(torch.sigmoid(logit).numpy())
        return np.concatenate(out)

    from sklearn.metrics import f1_score as _f1
    sv = scores(val)
    thr = select_or_fixed(y[val], sv, fixed_threshold)
    val_pred = (sv >= thr).astype(int)
    val_f1 = float(_f1(y[val], val_pred, average="macro", zero_division=0))
    val_afib = float(_f1(y[val], val_pred, pos_label=1, zero_division=0))
    st = scores(test)
    return {"model": family, "threshold": thr, "val_f1_macro": val_f1,
            "val_afib_f1": val_afib, **score_model(y[test], st, thr),
            "_pred": {"record_id": test.astype(str), "y": y[test], "p": st, "t": thr}}


def main() -> int:
    z = np.load(ROOT / "data" / "bundle" / "bundle.npz", allow_pickle=True)
    bundle = {k: z[k] for k in ("sig250", "residual", "rr20", "rr40", "mask",
                                "expert", "features", "names", "split", "label",
                                "prep_median", "prep_scale")}
    bundle["split"] = bundle["split"].astype(str)
    y = bundle["label"].astype(int)
    rows = []
    out = ROOT / "reports" / "metrics"
    out.mkdir(parents=True, exist_ok=True)
    for family in FAMILIES:
        row = train_one(family, bundle, None, y)
        pred = row.pop("_pred")
        pd.DataFrame(pred).to_csv(out / f"pred_{family}.csv", index=False)
        rows.append(row)
        print(family, "F1", round(row["f1_macro"], 4), flush=True)
    out.mkdir(parents=True, exist_ok=True)
    pd.DataFrame(rows).to_csv(out / "neural.csv", index=False)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
