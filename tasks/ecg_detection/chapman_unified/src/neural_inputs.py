"""Exact tensor routing for every neural family in the Chapman benchmark."""
from __future__ import annotations

import pathlib
import sys
from typing import Any

import numpy as np
import torch

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "src"))
from ecgdet.foundation_adapter import (  # noqa: E402
    MaskedSignalEncoder, mask_signal, ssl_reconstruction_loss,
)

__all__ = ["make_inputs", "pretrain_ssl"]


def _norm(x: np.ndarray, bundle: dict[str, Any]) -> torch.Tensor:
    median = bundle.get("prep_median", 0.0)
    scale = bundle.get("prep_scale", 1.0)
    arr = (np.asarray(x, dtype=np.float32) - median) / scale
    return torch.from_numpy(np.clip(np.nan_to_num(arr), -20, 20).astype(np.float32))


def make_inputs(bundle: dict[str, Any], idx: np.ndarray, family: str) -> tuple[torch.Tensor, ...]:
    """Return exactly the positional tensors each model's forward expects."""
    idx = np.asarray(idx, dtype=int)
    if "sig250" in bundle and np.asarray(bundle["sig250"]).shape[1:] != (12, 2500):
        raise ValueError("bundle sig250 must be (N, 12, 2500)")
    for key, expected in (("rr20", (20,)), ("rr40", (40,)), ("mask", (12,))):
        if key in bundle and np.asarray(bundle[key]).shape[1:] != expected:
            raise ValueError(f"bundle {key} must have shape (N, {expected})")
    # Expert features may legitimately be NaN (unavailable measurement); the
    # model must never receive them as NaN scores.
    for key in ("expert", "rr20", "rr40", "residual"):
        if key in bundle and not np.isfinite(bundle[key]).all():
            bundle[key] = np.nan_to_num(np.asarray(bundle[key], dtype=np.float32))
    sig = _norm(bundle["sig250"][idx], bundle)
    if family in ("cnn1d", "resnet1d", "tcn", "ssl_frozen", "ssl_linear", "ssl_finetune"):
        return (sig,)
    if family == "hybrid":
        return (sig,
                torch.from_numpy(np.asarray(bundle["rr20"][idx], dtype=np.float32)),
                torch.from_numpy(np.asarray(bundle["expert"][idx], dtype=np.float32)))
    if family == "modular":
        resid = _norm(bundle["residual"][idx], bundle)
        rr40 = torch.from_numpy(np.asarray(bundle["rr40"][idx], dtype=np.float32))
        mask = torch.from_numpy(np.asarray(bundle["mask"][idx], dtype=np.float32) > 0.5)
        return (sig, resid, rr40, mask)
    raise ValueError(f"unknown neural family: {family}")


def pretrain_ssl(sig: torch.Tensor, train_idx: np.ndarray,
                 epochs: int = 3, batch_size: int = 64,
                 seed: int = 42) -> MaskedSignalEncoder:
    """Train a fresh SSL encoder on the NEW train split only."""
    torch.manual_seed(seed)
    enc = MaskedSignalEncoder(n_leads=12, n_samples=2500, dim=64)
    opt = torch.optim.Adam(enc.parameters(), lr=1e-3)
    idx = np.asarray(train_idx, dtype=int)
    for _ in range(epochs):
        enc.train()
        for start in range(0, len(idx), batch_size):
            x = sig[idx[start:start + batch_size]]
            xm, keep = mask_signal(x, mask_prob=0.4, seed=seed)
            _, recon = enc(xm)
            loss = ssl_reconstruction_loss(recon, x, keep)
            opt.zero_grad(); loss.backward(); opt.step()
    return enc
