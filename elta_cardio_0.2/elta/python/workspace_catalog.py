"""Real workspace catalog: reads ECG-IR metadata from PostgreSQL and signals from HDF5.

Commands:
  list <out.json>
  load <source_key> <meta.json> <samples.bin>
  remove <source_key>

Uses PGHOST/PGPORT/PGUSER/PGDATABASE/PGPASSWORD. Source files are never modified.
"""
import json
import os
import sys

import psycopg

LIST_SQL = """
SELECT d.source_name, d.dataset_version, r.source_record_id, r.source_record_key, r.subject_key,
       s.signal_id,
       r.source_sha256, r.adapter_version,
       s.signal_id, s.storage_uri, s.channel_count, s.sample_count,
       s.native_fs_hz, s.import_fingerprint,
       (SELECT count(*) FROM elta.ecg_annotation a WHERE a.signal_id = s.signal_id) AS annotations,
       (SELECT count(*) FROM elta.ecg_annotation a WHERE a.signal_id = s.signal_id
          AND a.annotation_level = 'RECORD') AS record_level,
       (SELECT count(*) FROM elta.ecg_provenance p WHERE p.entity_id::uuid = s.signal_id) AS provenance,
       COALESCE(s.representation, 'native') AS representation,
       COALESCE((SELECT a.mapping_status FROM elta.ecg_annotation a
          WHERE a.signal_id = s.signal_id
          ORDER BY CASE a.mapping_status
            WHEN 'UNKNOWN' THEN 1 WHEN 'CONFLICT' THEN 2
            WHEN 'UNMAPPED' THEN 3 WHEN 'REVIEW' THEN 4 ELSE 5 END LIMIT 1), 'UNKNOWN') AS mapping_status,
       sp.split_name, m.fold_number, m.partition_name
FROM elta.ecg_signal s
JOIN elta.ecg_source_record r ON r.source_record_id = s.source_record_id
JOIN elta.ecg_dataset d ON d.dataset_id = r.dataset_id
LEFT JOIN elta.ecg_split_membership m ON m.source_record_id = r.source_record_id
LEFT JOIN elta.ecg_dataset_split sp ON sp.split_id = m.split_id
ORDER BY d.source_name, r.source_record_key, s.import_fingerprint
"""


def connect():
    return psycopg.connect(
        host=os.environ.get("PGHOST", "localhost"),
        port=os.environ.get("PGPORT", "5432"),
        user=os.environ.get("PGUSER", "postgres"),
        dbname=os.environ.get("PGDATABASE", "elta_test"),
        password=os.environ.get("PGPASSWORD", ""),
    )


def rows(conn, dataset_name=""):
    sql = LIST_SQL
    params = ()
    if dataset_name:
        head, tail = sql.rsplit("ORDER BY", 1)
        sql = head + "WHERE d.source_name = %s\nORDER BY" + tail
        params = (dataset_name,)
    with conn.cursor() as cur:
        cur.execute(sql, params)
        cols = [d[0] for d in cur.description]
        return [dict(zip(cols, r)) for r in cur.fetchall()]


def make_key(r):
    variant = r["representation"]
    base = f"{r['source_name']}|{r['source_record_key']}"
    if variant == "derived":
        fp = r["import_fingerprint"].hex()[:8] if r["import_fingerprint"] else ""
        return f"{base}|derived|{fp}"
    return f"{base}|{variant}" if variant else base


def do_list(out_path: str, dataset_name: str = "") -> int:
    with connect() as conn:
        items = rows(conn, dataset_name)
    result = []
    for r in items:
        result.append({
            "storageAvailable": bool(r["storage_uri"] and os.path.exists(r["storage_uri"])),
            "sourceKey": make_key(r),
            "signalId": str(r["signal_id"]) if r["signal_id"] else "",
            "sourceRecordId": str(r["source_record_id"]) if r["source_record_id"] else "",
            "datasetName": r["source_name"],
            "datasetVersion": r["dataset_version"],
            "sourceRecordKey": r["source_record_key"],
            "subjectKey": r["subject_key"] or "",
            "representation": r["representation"],
            "nativeFs": r["native_fs_hz"],
            "channelCount": int(r["channel_count"]),
            "sampleCount": int(r["sample_count"]),
            "annotationCount": int(r["annotations"]),
            "recordLevelAnnotations": int(r["record_level"]),
            "provenanceCount": int(r["provenance"]),
            "mappingStatus": r["mapping_status"],
            "storageUri": r["storage_uri"],
            "sourceSha256": r["source_sha256"].hex() if r["source_sha256"] else "",
            "importFingerprint": r["import_fingerprint"].hex() if r["import_fingerprint"] else "",
            "adapterVersion": r["adapter_version"] or "",
            "splitName": r["split_name"] or "",
            "splitFold": r["fold_number"] if r["fold_number"] is not None else 0,
            "splitPartition": r["partition_name"] or "",
        })
    with open(out_path, "w", encoding="utf-8") as w:
        json.dump(result, w, ensure_ascii=False)
    return 0


def do_load(key: str, meta_path: str, raw_path: str, dataset_name: str = "") -> int:
    import h5py
    import numpy as np

    with connect() as conn:
        match = next((r for r in rows(conn, dataset_name) if make_key(r) == key), None)
        if match is None:
            print(f"record not found: {key}", file=sys.stderr)
            return 3
        with conn.cursor() as cur:
            cur.execute(
                """SELECT channel_index, source_name, canonical_lead, unit, gain, adc_zero
                   FROM elta.ecg_channel WHERE signal_id=%s ORDER BY channel_index""",
                (match["signal_id"],),
            )
            channels = cur.fetchall()

    with h5py.File(match["storage_uri"], "r") as h5:
        data = h5["signal/data"]
        if data.ndim != 2 or data.dtype != np.dtype("float32"):
            print("invalid HDF5 signal layout", file=sys.stderr)
            return 4
        array = data[...]
        array.astype("<f4", copy=False).tofile(raw_path)
        shape = list(data.shape)
        fs_h5 = float(h5["time/sampling_rate_hz"][...])

    meta = {
        "sourceKey": key,
        "datasetName": match["source_name"],
        "sourceRecordKey": match["source_record_key"],
        "subjectKey": match["subject_key"] or "",
        "nativeFs": fs_h5,
        "shape": shape,
        "storageUri": match["storage_uri"],
        "channels": [
            {"index": int(c[0]), "sourceName": c[1], "canonicalLead": c[2],
             "unit": c[3], "gain": c[4], "adcZero": c[5]}
            for c in channels
        ],
    }
    with open(meta_path, "w", encoding="utf-8") as w:
        json.dump(meta, w, ensure_ascii=False)
    return 0


def do_block(key: str, start: int, count: int, channels_csv: str,
             meta_path: str, raw_path: str) -> int:
    """Читает только запрошенный диапазон отсчётов и выбранные каналы из HDF5."""
    import h5py
    import numpy as np

    with connect() as conn:
        match = next((r for r in rows(conn) if make_key(r) == key), None)
        if match is None:
            print(f"record not found: {key}", file=sys.stderr)
            return 3

    wanted = [c.strip() for c in channels_csv.split(",") if c.strip()]
    with h5py.File(match["storage_uri"], "r") as h5:
        ds = h5["signal/data"]
        total = int(ds.shape[1])
        leads = [x.decode("utf-8") if isinstance(x, bytes) else str(x)
                 for x in h5["channels/lead_names"][...]]
        if wanted:
            indices = [leads.index(name) for name in wanted if name in leads]
            if not indices:
                print("none of the requested leads exist", file=sys.stderr)
                return 4
        else:
            indices = list(range(len(leads)))
        actual_start = max(0, min(start, total))
        actual_end = total if count <= 0 else min(actual_start + count, total)
        block = np.ascontiguousarray(
            ds[indices, actual_start:actual_end], dtype="<f4"
        )
        block.tofile(raw_path)
        meta = {
            "sourceKey": key,
            "shape": [len(indices), actual_end - actual_start],
            "samplingRateHz": float(h5["time/sampling_rate_hz"][...]),
            "totalSamples": total,
            "actualStartSample": actual_start,
            "channelNames": [leads[i] for i in indices],
        }
    with open(meta_path, "w", encoding="utf-8") as w:
        json.dump(meta, w, ensure_ascii=False)
    return 0


def do_remove(key: str, dataset_name: str = "") -> int:
    with connect() as conn:
        with conn.cursor() as cur:
            match = next((r for r in rows(conn, dataset_name) if make_key(r) == key), None)
            if match is None:
                print(f"record not found: {key}", file=sys.stderr)
                return 3
            signal_id = match["signal_id"]
            source_id = None
            cur.execute("SELECT source_record_id FROM elta.ecg_signal WHERE signal_id=%s", (signal_id,))
            row = cur.fetchone()
            if row:
                source_id = row[0]
            cur.execute("DELETE FROM elta.ecg_provenance WHERE entity_id::uuid=%s", (signal_id,))
            cur.execute("DELETE FROM elta.ecg_annotation WHERE signal_id=%s", (signal_id,))
            cur.execute("DELETE FROM elta.ecg_channel WHERE signal_id=%s", (signal_id,))
            cur.execute("DELETE FROM elta.ecg_signal WHERE signal_id=%s", (signal_id,))
            if source_id:
                cur.execute("SELECT count(*) FROM elta.ecg_signal WHERE source_record_id=%s", (source_id,))
                if cur.fetchone()[0] == 0:
                    cur.execute("DELETE FROM elta.ecg_split_membership WHERE source_record_id=%s", (source_id,))
                    cur.execute("DELETE FROM elta.ecg_source_record WHERE source_record_id=%s", (source_id,))
    return 0


def main() -> int:
    if len(sys.argv) < 2:
        return 2
    cmd = sys.argv[1]
    if cmd == "list" and len(sys.argv) >= 3:
        return do_list(sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else "")
    if cmd == "load" and len(sys.argv) >= 5:
        return do_load(sys.argv[2], sys.argv[3], sys.argv[4],
                       sys.argv[5] if len(sys.argv) > 5 else "")
    if cmd == "block" and len(sys.argv) >= 8:
        return do_block(sys.argv[2], int(sys.argv[3]), int(sys.argv[4]),
                        sys.argv[5], sys.argv[6], sys.argv[7])
    if cmd == "remove" and len(sys.argv) >= 3:
        return do_remove(sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else "")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
