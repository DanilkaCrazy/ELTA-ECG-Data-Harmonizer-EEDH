"""ELTA HDF5 contract reader.

Usage: python hdf5_reader.py <input.h5> <output.bin>
Writes /signal/data as raw little-endian float32 and validates its shape/dtype.
"""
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
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
