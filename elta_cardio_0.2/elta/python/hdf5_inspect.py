"""Dump HDF5 signal metadata for contract tests."""
import json
import sys

import h5py


def decode(value) -> str:
    if isinstance(value, bytes):
        return value.decode("utf-8")
    return str(value)


def main() -> int:
    if len(sys.argv) < 3:
        return 2
    with h5py.File(sys.argv[1], "r") as h5:
        data = {
            "leads": [decode(x) for x in h5["channels/lead_names"][()].tolist()],
            "units": [decode(x) for x in h5["channels/units"][()].tolist()],
            "gains": [float(x) for x in h5["channels/gain"][()].tolist()],
            "fs": float(h5["time/sampling_rate_hz"][()]),
            "representation": str(h5["signal"].attrs["sample_representation"]),
        }
    with open(sys.argv[2], "w", encoding="utf-8") as f:
        json.dump(data, f, ensure_ascii=False)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
