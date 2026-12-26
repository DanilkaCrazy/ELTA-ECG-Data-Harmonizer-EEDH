"""ELTA HDF5 integrity check (no full-array copy to disk).

Usage: python hdf5_verify.py <file.h5> <channels> <samples> <fs_or_nan>
Validates shape, dtype, axis order, representation, channel metadata, fs and
finite values in chunks. Exits 3 on any violation.
"""
import hashlib
import json
import math
import sys

import h5py
import numpy as np

CHUNK = 100_000


def main() -> int:
    if len(sys.argv) < 5:
        print("h5 path, channels, samples and fs required", file=sys.stderr)
        return 2
    path = sys.argv[1]
    channels = int(sys.argv[2])
    samples = int(sys.argv[3])
    fs_expected = float(sys.argv[4])
    expected_digest = sys.argv[5] if len(sys.argv) > 5 else ""

    with h5py.File(path, "r") as h5:
        for group in ("signal", "channels", "time", "provenance", "annotations"):
            if group not in h5:
                raise ValueError(f"missing group: {group}")
        ds = h5["signal/data"]
        if ds.ndim != 2 or ds.shape != (channels, samples):
            raise ValueError(f"shape mismatch: {ds.shape}, expected {(channels, samples)}")
        if ds.dtype != np.dtype("float32"):
            raise ValueError(f"dtype mismatch: {ds.dtype}")
        if ds.attrs.get("axis_order") != "channel,sample":
            raise ValueError("axis_order mismatch")
        if h5["signal"].attrs.get("sample_representation") != "PHYSICAL_FLOAT32":
            raise ValueError("sample_representation mismatch")
        for name in ("lead_names", "units", "gain", "adc_zero", "availability"):
            if name not in h5["channels"] or len(h5["channels"][name]) != channels:
                raise ValueError(f"channel metadata mismatch: {name}")
        fs = float(h5["time/sampling_rate_hz"][...])
        if math.isnan(fs_expected):
            if not math.isnan(fs):
                raise ValueError("expected NaN sampling rate")
        elif not math.isfinite(fs) or abs(fs - fs_expected) > 1e-6:
            raise ValueError(f"sampling rate mismatch: {fs}, expected {fs_expected}")
        digest = hashlib.sha256()
        def text(value):
            return value.decode("utf-8") if isinstance(value, bytes) else str(value)
        digest.update(text(ds.attrs.get("axis_order")).encode("utf-8"))
        digest.update(text(h5["signal"].attrs.get("sample_representation")).encode("utf-8"))
        digest.update(np.asarray(h5["time/sampling_rate_hz"][...], dtype="<f8").tobytes())
        for name in ("lead_names", "units"):
            digest.update("|".join(text(x) for x in h5["channels"][name][...]).encode("utf-8"))
        for name in ("gain", "adc_zero", "availability"):
            digest.update(np.asarray(h5["channels"][name][...], dtype="<f8").tobytes())
        for start in range(0, samples, CHUNK):
            block = np.ascontiguousarray(ds[:, start:min(start + CHUNK, samples)], dtype="<f4")
            if not np.isfinite(block).all():
                raise ValueError("non-finite samples")
            digest.update(block.tobytes())
        content_sha256 = digest.hexdigest()
        if expected_digest and content_sha256 != expected_digest:
            raise ValueError("content digest mismatch")
    print(json.dumps({"ok": True, "shape": [channels, samples], "fs": fs_expected,
                      "content_sha256": content_sha256}, allow_nan=True))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except Exception as exc:
        print(str(exc), file=sys.stderr)
        raise SystemExit(3)
