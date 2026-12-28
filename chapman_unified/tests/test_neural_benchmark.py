"""Stage Chapman Task 4 — neural benchmark inputs and losses (TDD)."""
import pathlib
import sys

import numpy as np
import torch

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "src"))
sys.path.insert(0, str(ROOT.parent / "src"))
import neural_inputs as ni  # noqa: E402


def _bundle(n=4):
    rng = np.random.default_rng(0)
    return {
        "sig250": rng.normal(size=(n, 12, 2500)).astype(np.float32),
        "residual": rng.normal(size=(n, 12, 2500)).astype(np.float32),
        "rr20": np.full((n, 20), 0.5, dtype=np.float32),
        "rr40": np.full((n, 40), 0.5, dtype=np.float32),
        "mask": np.ones((n, 12), dtype=np.float32),
        "expert": rng.normal(size=(n, 67)).astype(np.float32),
    }


def test_cnn_input_shape():
    inp = ni.make_inputs(_bundle(), np.arange(4), "cnn1d")
    assert len(inp) == 1 and tuple(inp[0].shape) == (4, 12, 2500)


def test_hybrid_gets_rr20_and_expert():
    inp = ni.make_inputs(_bundle(), np.arange(4), "hybrid")
    assert len(inp) == 3
    assert tuple(inp[0].shape) == (4, 12, 2500)
    assert tuple(inp[1].shape) == (4, 20)
    assert tuple(inp[2].shape) == (4, 67)


def test_modular_gets_rr40_residual_mask():
    inp = ni.make_inputs(_bundle(), np.arange(4), "modular")
    assert len(inp) == 4
    assert tuple(inp[1].shape) == (4, 12, 2500)
    assert tuple(inp[2].shape) == (4, 40)
    assert tuple(inp[3].shape) == (4, 12)


def test_tcn_loss_without_atrial_target_is_finite():
    from ecgdet.two_stream_tcn import TwoStreamTCN, multitask_loss
    net = TwoStreamTCN(12, 2500)
    x = torch.randn(2, 12, 2500)
    q, a, logit = net(x)
    loss, parts = multitask_loss(x, q, a, logit, torch.tensor([0.0, 1.0]), atrial_true=None)
    assert torch.isfinite(loss)
    assert parts["atr"] is None


def test_ssl_variants_retrain_on_new_train_only(monkeypatch):
    captured = {}

    class FakeEncoder:
        def __init__(self, *args, **kwargs):
            self.p = torch.nn.Parameter(torch.zeros(1))

        def parameters(self):
            return [self.p]

        def train(self):
            return self

        def __call__(self, x):
            return self.forward(x)

        def forward(self, x):
            captured.setdefault("n", 0)
            captured["n"] += int(x.shape[0])
            return torch.zeros((x.shape[0], 4)), x * self.p

    monkeypatch.setattr(ni, "MaskedSignalEncoder", FakeEncoder)
    sig = torch.randn(10, 12, 2500)
    ni.pretrain_ssl(sig, np.arange(6), epochs=1)
    assert captured["n"] == 6
