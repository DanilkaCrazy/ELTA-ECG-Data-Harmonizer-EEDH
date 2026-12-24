"""PTB-XL 1.0.3 metadata reader (CSV only, no signal parsing).

Commands:
  row <ptbxl_database.csv> <ecg_id> <out.json>
  statement <scp_statements.csv> <code> <out.json>
  validate <ptbxl_database.csv> <out.json>
"""
import ast
import csv
import json
import os
import sys


def read_row(csv_path: str, ecg_id: str, out: str) -> int:
    with open(csv_path, "r", encoding="utf-8", newline="") as f:
        for row in csv.DictReader(f):
            if row["ecg_id"].strip() != str(ecg_id).strip():
                continue
            codes = ast.literal_eval(row["scp_codes"])
            data = {
                "ecg_id": int(row["ecg_id"]),
                "patient_id": int(float(row["patient_id"])),
                "strat_fold": int(row["strat_fold"]),
                "age": row.get("age", ""),
                "sex": row.get("sex", ""),
                "filename_hr": row["filename_hr"].strip(),
                "filename_lr": row["filename_lr"].strip(),
                "scp_codes": [{"code": str(k), "value": float(v)} for k, v in codes.items()],
            }
            with open(out, "w", encoding="utf-8") as w:
                json.dump(data, w, ensure_ascii=False)
            return 0
    print(f"ecg_id {ecg_id} not found", file=sys.stderr)
    return 3


def read_statement(csv_path: str, code: str, out: str) -> int:
    with open(csv_path, "r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f)
        key = reader.fieldnames[0]
        for row in reader:
            if row[key].strip() != code.strip():
                continue
            data = {
                "code": code,
                "description": row.get("description", ""),
                "diagnostic_class": row.get("diagnostic_class", ""),
                "diagnostic_subclass": row.get("diagnostic_subclass", ""),
                "statement_category": row.get("Statement Category", ""),
                "rhythm": row.get("rhythm", ""),
                "form": row.get("form", ""),
                "diagnostic": row.get("diagnostic", ""),
            }
            with open(out, "w", encoding="utf-8") as w:
                json.dump(data, w, ensure_ascii=False)
            return 0
    with open(out, "w", encoding="utf-8") as w:
        json.dump({"code": code, "description": "", "diagnostic_class": "",
                   "diagnostic_subclass": "", "statement_category": "UNKNOWN"}, w)
    return 0


def validate(csv_path: str, out: str) -> int:
    total = 0
    ids = set()
    duplicates = 0
    missing_files = 0
    folds = {}
    with open(csv_path, "r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f)
        required = {"ecg_id", "patient_id", "strat_fold", "scp_codes", "filename_hr"}
        if not required.issubset(reader.fieldnames or []):
            print("missing required columns", file=sys.stderr)
            return 3
        for row in reader:
            total += 1
            key = row["ecg_id"].strip()
            if key in ids:
                duplicates += 1
            ids.add(key)
            folds[row["strat_fold"]] = folds.get(row["strat_fold"], 0) + 1
            if not row["filename_hr"].strip():
                missing_files += 1
    with open(out, "w", encoding="utf-8") as w:
        json.dump({"total": total, "unique_ecg_ids": len(ids), "duplicates": duplicates,
                   "missing_signal_paths": missing_files, "folds": folds}, w)
    return 0


def signal_manifest(signal_path: str, db_csv: str, statements_csv: str, out: str) -> int:
    import hashlib
    files = [signal_path + ".hea", signal_path + ".dat", db_csv, statements_csv]
    hashes = {}
    for path in files:
        if not path or not os.path.exists(path):
            continue
        digest = hashlib.sha256()
        with open(path, "rb") as f:
            for chunk in iter(lambda: f.read(1024 * 1024), b""):
                digest.update(chunk)
        hashes[os.path.basename(path)] = digest.hexdigest()
    manifest_sha = hashlib.sha256(json.dumps(hashes, sort_keys=True).encode("utf-8")).hexdigest()
    with open(out, "w", encoding="utf-8") as w:
        json.dump({"files": hashes, "manifest_sha256": manifest_sha}, w, ensure_ascii=False)
    return 0


def main() -> int:
    if len(sys.argv) < 2:
        return 2
    cmd = sys.argv[1]
    if cmd == "row":
        return read_row(sys.argv[2], sys.argv[3], sys.argv[4])
    if cmd == "statement":
        return read_statement(sys.argv[2], sys.argv[3], sys.argv[4])
    if cmd == "validate":
        return validate(sys.argv[2], sys.argv[3])
    if cmd == "signal_manifest":
        return signal_manifest(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5])
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
