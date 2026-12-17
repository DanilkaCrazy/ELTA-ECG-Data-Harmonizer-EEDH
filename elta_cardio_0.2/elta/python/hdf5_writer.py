"""ELTA HDF5 contract writer.

Usage: python hdf5_writer.py <descriptor.json> <output.h5>
Reads real float32 samples from descriptor['data_path'] (raw little-endian),
validates shape [channels, samples], finite policy, then writes chunked datasets.
"""
import json
import math
import sys

import h5py
import numpy as np


def fail(message: str) -> int:
    print(message, file=sys.stderr)
    return 3


def main() -> int:
    if len(sys.argv) < 3:
        return fail("descriptor and output paths required")
    with open(sys.argv[1], "r", encoding="utf-8") as f:
        d = json.load(f)
    data_path = d.get("data_path")
    if not data_path:
        return fail("data_path is required: signal samples must be provided")
    n_ch = int(d["channel_count"])
    n_samples = int(d["sample_count"])
    samples = np.fromfile(data_path, dtype="<f4")
    if samples.size != n_ch * n_samples:
        return fail(f"shape mismatch: got {samples.size}, expected {n_ch * n_samples}")
    array = samples.reshape((n_ch, n_samples))
    if not d.get("allow_non_finite", False) and not np.isfinite(array).all():
        return fail("non-finite sample and allow_non_finite is false")

    with h5py.File(sys.argv[2], "w") as h5:
        signal = h5.create_group("signal")
        dataset = signal.create_dataset(
            "data", data=array, dtype="f4", chunks=True, compression="gzip"
        )
        dataset.attrs["axis_order"] = d["time"]["axis_order"]
        signal.attrs["sample_representation"] = d["signal"]["sample_representation"]
        channels = h5.create_group("channels")
        for key in ("lead_names", "units", "gain", "adc_zero", "availability"):
            channels.create_dataset(key, data=d["channels"][key])
        time = h5.create_group("time")
        fs = d["time"]["sampling_rate_hz"]
        time.create_dataset("sampling_rate_hz", data=float(fs) if fs is not None else np.nan)
        start = d.get("start_time")
        if start is not None:
            time.create_dataset("start_time", data=str(start))
        time.create_dataset(
            "duration_seconds",
            data=n_samples / float(fs) if fs is not None else np.nan,
        )
        h5.create_group("annotations")
        prov = h5.create_group("provenance")
        for key, value in d.get("provenance", {}).items():
            prov.attrs[key] = str(value)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
