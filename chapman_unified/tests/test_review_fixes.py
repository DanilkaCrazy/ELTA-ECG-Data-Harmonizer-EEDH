"""Regression tests for the final code-review findings (TDD)."""
import hashlib
import json
import pathlib
import sys

import numpy as np
import pytest
import yaml

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import run_winner  # noqa: E402
import benchmark_neural as bn  # noqa: E402


def test_clean_result_removes_numpy_pred_arrays():
    row = {"model": "rf", "f1_macro": 0.5,
           "_pred": {"y": np.array([1, 0]), "p": np.array([0.8, 0.2])}}
    clean = run_winner.clean_result(row)
    json.dumps(clean)  # must not raise
    assert "_pred" not in clean


def test_verify_frozen_requires_bundle_hash(tmp_path):
    cfg = tmp_path / "winner.yaml"
    cfg.write_text(yaml.safe_dump({
        "model": "rf", "threshold": 0.4, "seed": 42,
        "bundle": str(ROOT / "data" / "bundle" / "bundle.npz"),
        "features": ["f1"],
    }), encoding="utf-8")
    with pytest.raises(RuntimeError, match="bundle_sha256"):
        run_winner.verify_frozen(cfg)


def test_verify_frozen_rejects_wrong_bundle_hash(tmp_path):
    real = ROOT / "data" / "bundle" / "bundle.npz"
    cfg = tmp_path / "winner.yaml"
    cfg.write_text(yaml.safe_dump({
        "model": "rf", "threshold": 0.4, "seed": 42, "bundle": str(real),
        "bundle_sha256": "0" * 64, "features": ["f1"],
        "features_sha256": hashlib.sha256(b"f1").hexdigest(),
    }), encoding="utf-8")
    with pytest.raises(RuntimeError, match="bundle hash mismatch"):
        run_winner.verify_frozen(cfg)


def test_select_or_fixed_uses_frozen_threshold():
    y = np.array([1, 0, 1, 0])
    s = np.array([0.9, 0.1, 0.8, 0.2])
    assert bn.select_or_fixed(y, s, 0.73) == 0.73
    assert 0 <= bn.select_or_fixed(y, s, None) <= 1


def test_ssl_pretrain_input_is_normalized_like_scoring(monkeypatch):
    captured = {}

    def fake_pretrain(sig, idx, **kwargs):
        captured["sig"] = sig.clone()
        return object()

    monkeypatch.setattr(bn, "pretrain_ssl", fake_pretrain)
    rng = np.random.default_rng(0)
    n = 16
    bundle = {
        "sig250": rng.normal(size=(n, 12, 2500)).astype(np.float32),
        "residual": rng.normal(size=(n, 12, 2500)).astype(np.float32),
        "rr20": np.full((n, 20), 0.5, dtype=np.float32),
        "rr40": np.full((n, 40), 0.5, dtype=np.float32),
        "mask": np.ones((n, 12), dtype=np.float32),
        "expert": rng.normal(size=(n, 67)).astype(np.float32),
        "split": np.array(["train"] * 10 + ["val"] * 3 + ["test"] * 3),
        "prep_median": np.full((1, 12, 1), 1.0, dtype=np.float32),
        "prep_scale": np.full((1, 12, 1), 2.0, dtype=np.float32),
    }
    from ecgdet.foundation_adapter import MaskedSignalEncoder

    class FakeEnc:
        def __init__(self, *a, **k):
            self.p = __import__("torch").nn.Parameter(__import__("torch").zeros(1))

        def parameters(self):
            return [self.p]

        def eval(self):
            return self

        def train(self):
            return self

        def __call__(self, x):
            return __import__("torch").zeros((x.shape[0], 64)), x * self.p

    monkeypatch.setattr(bn, "MaskedSignalEncoder", FakeEnc)
    # Training the tiny SSL head is not needed for this assertion; just check
    # that pretrain received the same normalized tensor used for scoring.
    bundle["label"] = np.array([1, 0] * 8)
    try:
        bn.train_one("ssl_frozen", bundle, None, bundle["label"])
    except Exception:
        pass
    expected = bn.make_inputs(bundle, np.arange(n), "ssl_frozen")[0]
    assert "sig" in captured
    assert np.allclose(captured["sig"].numpy(), expected.numpy())
