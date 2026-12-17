"""ELTA HDF5 contract writer.

Usage: python hdf5_writer.py <descriptor.json> <output.h5>
Creates groups /signal, /channels, /time, /annotations, /provenance.
"""
import json
import sys

import h5py
import numpy as np


def main() -> int:
    if len(sys.argv) < 3:
        print("descriptor and output paths required", file=sys.stderr)
        return 2
    with open(sys.argv[1], "r", encoding="utf-8") as f:
        d = json.load(f)
    with h5py.File(sys.argv[2], "w") as h5:
        signal = h5.create_group("signal")
        n_ch = int(d["channel_count"])
        n_samples = int(d["sample_count"])
        # Оси зафиксированы; данные заполняются адаптером через dataset 'data'.
        dataset = signal.create_dataset(
            "data", shape=(n_ch, n_samples), dtype="f4", fillvalue=0.0
        )
        dataset.attrs["axis_order"] = d["time"]["axis_order"]
        signal.attrs["sample_representation"] = d["signal"]["sample_representation"]
        channels = h5.create_group("channels")
        for key in ("lead_names", "units", "gain", "adc_zero", "availability"):
            channels.create_dataset(key, data=d["channels"][key])
        time = h5.create_group("time")
        fs = d["time"]["sampling_rate_hz"]
        if fs is not None:
            time.create_dataset("sampling_rate_hz", data=float(fs))
        else:
            time.create_dataset("sampling_rate_hz", data=np.nan)
        time.create_dataset("start_time", data=d.get("provenance", {}).get("representation", ""))
        time.create_dataset("duration_seconds", data=n_samples / float(fs) if fs else np.nan)
        h5.create_group("annotations")
        prov = h5.create_group("provenance")
        for key, value in d.get("provenance", {}).items():
            prov.attrs[key] = str(value)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
