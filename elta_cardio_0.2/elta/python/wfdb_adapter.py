"""ELTA WFDB adapter backed by the official `wfdb` Python library.

Commands:
  inspect <record> <out.json>
  read_signal_block <record> <start> <count> <out.bin>   (physical float32, [channels, samples])
  read_annotations <record> <start> <end> <out.json>

The source record is never modified. Axis conversion [samples, channels] -> [channels, samples]
is explicit here and covered by the C++ integration test.
"""
import hashlib
import json
import os
import sys

import numpy as np
import wfdb

BEATS = set(list("NLA VRaJSFejaEfQ?"))
ANNOTATION_EXTENSIONS = ("atr", "qrs", "ann", "ari")


def inspect(record: str, out: str) -> int:
    h = wfdb.rdheader(record)
    data = {
        "record_name": h.record_name,
        "fs": float(h.fs),
        "n_sig": int(h.n_sig),
        "sig_len": int(h.sig_len),
        "sig_name": list(h.sig_name),
        "units": list(h.units),
        "adc_gain": [float(x) for x in h.adc_gain],
        "adc_zero": [float(x) for x in h.adc_zero],
        "baseline": [float(x) for x in h.baseline],
        "fmt": list(h.fmt),
        "file_name": list(h.file_name),
        "comments": list(h.comments),
    }
    with open(out, "w", encoding="utf-8") as f:
        json.dump(data, f, ensure_ascii=False)
    return 0


def read_signal_block(record: str, start: int, count: int, out: str) -> int:
    # WFDB 5.x требует sampto <= sig_len; для коротких представлений (PTB-XL lr)
    # обрезаем запрошенный блок до реальной длины сигнала.
    sig_len = int(wfdb.rdheader(record).sig_len)
    start = max(0, min(start, sig_len))
    end = min(start + max(0, count), sig_len)
    r = wfdb.rdrecord(record, sampfrom=start, sampto=end, physical=True)
    array = np.asarray(r.p_signal, dtype="<f4")  # [samples, channels]
    transposed = np.ascontiguousarray(array.T)   # [channels, samples] — явное преобразование
    transposed.tofile(out)
    return 0


def classify_annotation(symbol: str, note: str) -> str:
    note = (note or "").strip()
    # Маркеры ритма проверяются до сокращений: '+' в WFDB означает смену ритма.
    if symbol == "+" or note.startswith("("):
        return "RHYTHM"
    if symbol in BEATS:
        return "BEAT"
    return "EVENT"


def read_annotations(record: str, start: int, end: int, out: str) -> int:
    # WFDB beat annotations exist in MIT-BIH; Chapman 1.0.0 stores record-level
    # SNOMED CT codes in header comments instead. Never invent beat events.
    if not os.path.exists(record + ".atr"):
        header = wfdb.rdheader(record)
        items = []
        for line in header.comments:
            if not (line.startswith("Dx:") or line.startswith("#Dx:")):
                continue
            payload = line[4:] if line.startswith("Dx:") else line[5:]
            for ordinal, code in enumerate(payload.split(",")):
                code = code.strip()
                if code:
                    items.append({
                        "sample": None, "symbol": code, "aux_note": "",
                        "level": "RECORD", "ordinal": ordinal,
                        "source_file": os.path.basename(record) + ".hea",
                        "source_system": "Chapman-SNOMED-CT", "method": "wfdb.rdheader",
                    })
        with open(out, "w", encoding="utf-8") as f:
            json.dump(items, f, ensure_ascii=False)
        return 0
    a = wfdb.rdann(record, "atr", sampfrom=start, sampto=end)
    items = []
    for ordinal, (sample, symbol, note) in enumerate(zip(
        a.sample, a.symbol, getattr(a, "aux_note", [""] * len(a.symbol))
    )):
        note = str(note).replace("\x00", "")
        items.append({
            "sample": int(sample),             # абсолютная координата исходной записи
            "symbol": str(symbol),
            "aux_note": note,
            "level": classify_annotation(str(symbol), note),
            "ordinal": ordinal,
            "source_file": os.path.basename(record) + ".atr",
            "source_system": "MIT-BIH/atr",
            "method": "wfdb.rdann",
        })
    with open(out, "w", encoding="utf-8") as f:
        json.dump(items, f, ensure_ascii=False)
    return 0


def write_manifest(record: str, out: str) -> int:
    header = wfdb.rdheader(record)
    files = set(header.file_name)
    base = os.path.basename(record)
    header_file = base + ".hea"
    if os.path.exists(os.path.join(os.path.dirname(record), header_file)):
        files.add(header_file)
    for ext in ANNOTATION_EXTENSIONS:
        candidate = f"{base}.{ext}"
        if os.path.exists(os.path.join(os.path.dirname(record), candidate)):
            files.add(candidate)
    hashes = {}
    for name in sorted(files):
        path = os.path.join(os.path.dirname(record), name)
        digest = hashlib.sha256()
        with open(path, "rb") as f:
            for chunk in iter(lambda: f.read(1024 * 1024), b""):
                digest.update(chunk)
        hashes[name] = digest.hexdigest()
    manifest_sha256 = hashlib.sha256(
        json.dumps(hashes, sort_keys=True).encode("utf-8")
    ).hexdigest()
    with open(out, "w", encoding="utf-8") as f:
        json.dump({"record": base, "files": hashes, "manifest_sha256": manifest_sha256}, f, ensure_ascii=False)
    return 0


def main() -> int:
    if len(sys.argv) < 2:
        print("command required", file=sys.stderr)
        return 2
    command = sys.argv[1]
    if command == "inspect":
        return inspect(sys.argv[2], sys.argv[3])
    if command == "read_signal_block":
        return read_signal_block(sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), sys.argv[5])
    if command == "read_annotations":
        return read_annotations(sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), sys.argv[5])
    if command == "manifest":
        return write_manifest(sys.argv[2], sys.argv[3])
    print("unknown command", file=sys.stderr)
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
