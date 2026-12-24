"""ELTA HDF5 contract reader.

Usage: python hdf5_reader.py <input.h5> <output.bin> [metadata.json]
Writes /signal/data as raw little-endian float32 and validates its shape/dtype.
With the optional third argument, dumps channel/time/provenance attributes to JSON.
"""
import json
import sys

import h5py
import numpy as np


def main() -> int:
    if len(sys.argv) < 3:
        print("input and output paths required", file=sys.stderr)
        return 2
    with h5py.File(sys.argv[1], "r") as h5:
        dataset = h5["signal/data"]
        if dataset.ndim != 2:
            print("expected [channels, samples]", file=sys.stderr)
            return 3
        if dataset.dtype != np.dtype("float32"):
            print("expected float32", file=sys.stderr)
            return 3
        array = dataset[...]
        array.astype("<f4", copy=False).tofile(sys.argv[2])
        if len(sys.argv) > 3:
            meta = {
                "shape": list(dataset.shape),
                "axis_order": dataset.attrs.get("axis_order"),
                "sample_representation": h5["signal"].attrs.get("sample_representation"),
                "lead_names": [x.decode("utf-8") if isinstance(x, bytes) else str(x)
                               for x in h5["channels/lead_names"][...]],
                "units": [x.decode("utf-8") if isinstance(x, bytes) else str(x)
                          for x in h5["channels/units"][...]],
                "gain": [float(x) for x in h5["channels/gain"][...]],
                "adc_zero": [float(x) for x in h5["channels/adc_zero"][...]],
                "sampling_rate_hz": float(h5["time/sampling_rate_hz"][...]),
                "duration_seconds": float(h5["time/duration_seconds"][...]),
            }
            with open(sys.argv[3], "w", encoding="utf-8") as w:
                json.dump(meta, w, ensure_ascii=False)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
