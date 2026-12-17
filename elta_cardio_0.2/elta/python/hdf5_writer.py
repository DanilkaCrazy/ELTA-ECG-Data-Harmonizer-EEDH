"""ELTA HDF5 contract writer.

Usage: python hdf5_writer.py <descriptor.json> <output.h5>
Reads real float32 samples from descriptor['data_path'] (raw little-endian),
validates shape [channels, samples], finite policy, then writes chunked datasets.
"""
import json
import os
import sys

import h5py
import numpy as np

BLOCK_SAMPLES = 100_000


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
    expected_bytes = n_ch * n_samples * 4
    actual_bytes = os.path.getsize(data_path)
    if actual_bytes != expected_bytes:
        return fail(f"shape mismatch: {actual_bytes} bytes, expected {expected_bytes}")

    with h5py.File(sys.argv[2], "w") as h5:
        signal = h5.create_group("signal")
        dataset = signal.create_dataset(
            "data", shape=(n_ch, n_samples), dtype="f4", chunks=True, compression="gzip"
        )
        # Потоковая запись: исходный файл читается блоками, весь сигнал не держится в памяти.
        with open(data_path, "rb") as source:
            start = 0
            while start < n_samples:
                count = min(BLOCK_SAMPLES, n_samples - start)
                block = np.fromfile(source, dtype="<f4", count=n_ch * count)
                if block.size != n_ch * count:
                    return fail("short read from source file")
                if not d.get("allow_non_finite", False) and not np.isfinite(block).all():
                    return fail("non-finite sample and allow_non_finite is false")
                dataset[:, start:start + count] = block.reshape((n_ch, count))
                start += count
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
