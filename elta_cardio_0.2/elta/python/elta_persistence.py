"""ELTA PostgreSQL persistence for ECG-IR (real transactions, no placeholders).

Connection is taken from PGHOST/PGPORT/PGUSER/PGDATABASE/PGPASSWORD environment
variables. No credentials are stored in files or passed through CLI arguments.
Commands:
  import <descriptor.json>   -> inserts dataset/record/signal/channels/annotations/provenance
  verify <dataset_name> <source_record_key> <fingerprint_hex> -> JSON counts
"""
import json
import os
import sys
import uuid

import psycopg


def connect():
    return psycopg.connect(
        host=os.environ.get("PGHOST", "localhost"),
        port=os.environ.get("PGPORT", "5432"),
        user=os.environ.get("PGUSER", "postgres"),
        dbname=os.environ.get("PGDATABASE", "elta_test"),
        password=os.environ.get("PGPASSWORD", ""),
    )


def as_uuid(value, default=None):
    return uuid.UUID(str(value)) if value else (default or uuid.uuid4())


def do_import(descriptor_path: str) -> int:
    with open(descriptor_path, "r", encoding="utf-8") as f:
        d = json.load(f)
    fingerprint = bytes.fromhex(d["import_fingerprint"])
    dataset_id = as_uuid(d.get("dataset_id"))
    source_id = as_uuid(d.get("source_record_id"))
    signal_id = as_uuid(d.get("signal_id"))
    try:
        with connect() as conn:
            with conn.cursor() as cur:
                cur.execute(
                    """INSERT INTO elta.ecg_dataset
                       (dataset_id, source_name, dataset_version, adapter_id, adapter_version, cdm_profile)
                       VALUES (%s,%s,%s,%s,%s,%s)
                       ON CONFLICT (source_name, dataset_version, adapter_version) DO NOTHING""",
                    (dataset_id, d["dataset_name"], d.get("dataset_version", "1.0.0"),
                     d["adapter_id"], d["adapter_version"], d.get("cdm_profile", "5.5")),
                )
                cur.execute(
                    """SELECT dataset_id FROM elta.ecg_dataset
                       WHERE source_name=%s AND dataset_version=%s AND adapter_version=%s""",
                    (d["dataset_name"], d.get("dataset_version", "1.0.0"), d["adapter_version"]),
                )
                dataset_id = cur.fetchone()[0]
                cur.execute(
                    """INSERT INTO elta.ecg_source_record
                       (source_record_id, dataset_id, source_record_key, adapter_version,
                        subject_key, source_sha256, source_representation, signal_present, annotations_present)
                       VALUES (%s,%s,%s,%s,%s,%s,%s,%s,%s)
                       ON CONFLICT (dataset_id, source_record_key, adapter_version) DO NOTHING""",
                    (source_id, dataset_id, d["source_record_key"], d["adapter_version"],
                     d.get("subject_key"), bytes.fromhex(d.get("source_sha256", "")),
                     d.get("source_representation", "NATIVE_DIGITAL"), True, bool(d.get("annotations"))),
                )
                cur.execute(
                    """SELECT source_record_id, source_sha256 FROM elta.ecg_source_record
                       WHERE dataset_id=%s AND source_record_key=%s AND adapter_version=%s""",
                    (dataset_id, d["source_record_key"], d["adapter_version"]),
                )
                row = cur.fetchone()
                if row is None:
                    raise RuntimeError("source record insert failed")
                source_id, stored_sha = row
                new_sha = bytes.fromhex(d.get("source_sha256", ""))
                if stored_sha != new_sha:
                    raise RuntimeError(
                        "SOURCE_CONTENT_CHANGED: source_sha256 differs from the stored "
                        "value for this source_record_key"
                    )
                cur.execute(
                    """INSERT INTO elta.ecg_signal
                       (signal_id, source_record_id, storage_uri, storage_format, schema_version,
                        channel_count, sample_count, native_fs_hz, representation,
                        sample_representation, origin, axis_order, import_fingerprint,
                        omop_procedure_occurrence_id)
                       VALUES (%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s)
                       ON CONFLICT (source_record_id, import_fingerprint) DO NOTHING""",
                    (signal_id, source_id, d["storage_uri"], "HDF5", 1,
                     int(d["channel_count"]), int(d["sample_count"]), d.get("native_fs_hz"),
                     d.get("representation", "native"),
                     d.get("sample_representation", "PHYSICAL_FLOAT32"), d.get("origin", "SOURCE"),
                     d.get("axis_order", "channel,sample"), fingerprint, d.get("omop_procedure_occurrence_id")),
                )
                cur.execute(
                    "SELECT signal_id, storage_uri FROM elta.ecg_signal WHERE source_record_id=%s AND import_fingerprint=%s",
                    (source_id, fingerprint),
                )
                row = cur.fetchone()
                if row is None:
                    raise RuntimeError("signal insert failed")
                signal_id, stored_uri = row
                if stored_uri != d["storage_uri"]:
                    raise RuntimeError(f"CONFLICT: fingerprint already stored with storage_uri={stored_uri}")
                for ch in d.get("channels", []):
                    cur.execute(
                        """INSERT INTO elta.ecg_channel
                           (channel_id, signal_id, channel_index, source_name, canonical_lead, unit,
                            gain, adc_zero, availability, provenance_type)
                           VALUES (%s,%s,%s,%s,%s,%s,%s,%s,%s,%s)
                           ON CONFLICT (signal_id, channel_index) DO NOTHING""",
                        (uuid.uuid4(), signal_id, int(ch["index"]), ch.get("source_name"),
                         ch.get("canonical_lead"), ch.get("unit"), ch.get("gain"),
                         ch.get("adc_zero"), bool(ch.get("available", True)), ch.get("provenance", "MEASURED")),
                    )
                for a in d.get("annotations", []):
                    annotation_id = uuid.uuid5(
                        uuid.NAMESPACE_URL,
                        "|".join(str(x) for x in (
                            source_id, a.get("level", "BEAT"), a.get("source_code", ""),
                            a.get("sample_index"), a.get("start_sample"), a.get("source_file", ""),
                            a.get("ordinal"), a.get("method", ""), a.get("aux_note", ""),
                            json.dumps(a.get("source_payload", {}), sort_keys=True),
                            a.get("mapping_status", "UNMAPPED"),
                        )),
                    )
                    cur.execute(
                        """INSERT INTO elta.ecg_annotation
                           (annotation_id, source_record_id, signal_id, annotation_level,
                            source_code, source_system, sample_index, start_sample, method,
                            mapping_status, source_payload)
                           VALUES (%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s)
                           ON CONFLICT (annotation_id) DO NOTHING""",
                        (annotation_id, source_id, signal_id, a.get("level", "BEAT"),
                         a.get("source_code", ""), a.get("source_system", ""),
                         a.get("sample_index"), a.get("start_sample"),
                         a.get("method", "wfdb"), a.get("mapping_status", "UNMAPPED"),
                         json.dumps(a.get("source_payload", {}), ensure_ascii=False)),
                    )
                split = d.get("split")
                membership = d.get("membership")
                if split and membership:
                    split_id = uuid.uuid5(uuid.NAMESPACE_URL, f"{dataset_id}|{split['name']}|{split['version']}")
                    cur.execute(
                        """INSERT INTO elta.ecg_dataset_split
                           (split_id, dataset_id, split_name, split_version, split_source)
                           VALUES (%s,%s,%s,%s,%s)
                           ON CONFLICT (dataset_id, split_name, split_version) DO NOTHING""",
                        (split_id, dataset_id, split["name"], split["version"], split.get("source", "")),
                    )
                    cur.execute(
                        """INSERT INTO elta.ecg_split_membership
                           (split_id, source_record_id, subject_key, fold_number, partition_name)
                           VALUES (%s,%s,%s,%s,%s)
                           ON CONFLICT (split_id, source_record_id) DO NOTHING""",
                        (split_id, source_id, membership["subject_key"],
                         int(membership["fold"]), membership["partition"]),
                    )
                provenance_id = uuid.uuid5(
                    uuid.NAMESPACE_URL,
                    f"{signal_id}|{d['adapter_id']}|{d['adapter_version']}|{d['storage_uri']}",
                )
                cur.execute(
                    """INSERT INTO elta.ecg_provenance
                       (provenance_id, entity_type, entity_id, source_uri, adapter_id, adapter_version,
                        cdm_profile, recorded_at, history)
                       VALUES (%s,%s,%s,%s,%s,%s,%s,now(),%s)
                       ON CONFLICT (provenance_id) DO NOTHING""",
                    (provenance_id, "ECG_SIGNAL", str(signal_id), d["storage_uri"], d["adapter_id"],
                     d["adapter_version"], d.get("cdm_profile", "5.5"), json.dumps({"import": d.get("provenance", {})})),
                )
                # Регистрация в журнале в той же транзакции, что и ecg_signal.
                if d.get("operation_id"):
                    cur.execute(
                        """UPDATE elta.ecg_import_operation
                           SET publication_status='REGISTERED', finished_at=now(), detail=NULL
                           WHERE operation_id=%s""",
                        (uuid.UUID(d["operation_id"]),),
                    )
    except Exception as exc:
        print(json.dumps({"error": str(exc)}), file=sys.stderr)
        return 1
    print(json.dumps({"signal_id": str(signal_id)}))
    return 0


def verify(dataset_name: str, source_key: str, fingerprint_hex: str) -> int:
    try:
        fingerprint = bytes.fromhex(fingerprint_hex)
        with connect() as conn:
            with conn.cursor() as cur:
                cur.execute(
                    """SELECT count(*) FROM elta.ecg_signal s
                       JOIN elta.ecg_source_record r ON r.source_record_id=s.source_record_id
                       JOIN elta.ecg_dataset d ON d.dataset_id=r.dataset_id
                       WHERE d.source_name=%s AND r.source_record_key=%s AND s.import_fingerprint=%s""",
                    (dataset_name, source_key, fingerprint),
                )
                signals = cur.fetchone()[0]
                cur.execute(
                    """SELECT count(*) FROM elta.ecg_channel c
                       JOIN elta.ecg_signal s ON s.signal_id=c.signal_id
                       JOIN elta.ecg_source_record r ON r.source_record_id=s.source_record_id
                       JOIN elta.ecg_dataset d ON d.dataset_id=r.dataset_id
                       WHERE d.source_name=%s AND r.source_record_key=%s AND s.import_fingerprint=%s""",
                    (dataset_name, source_key, fingerprint),
                )
                channels = cur.fetchone()[0]
                cur.execute(
                    """SELECT count(*) FROM elta.ecg_annotation a
                       JOIN elta.ecg_signal s ON s.signal_id=a.signal_id
                       JOIN elta.ecg_source_record r ON r.source_record_id=s.source_record_id
                       JOIN elta.ecg_dataset d ON d.dataset_id=r.dataset_id
                       WHERE d.source_name=%s AND r.source_record_key=%s AND s.import_fingerprint=%s""",
                    (dataset_name, source_key, fingerprint),
                )
                annotations = cur.fetchone()[0]
                cur.execute(
                    """SELECT count(*) FROM elta.ecg_provenance p
                       JOIN elta.ecg_signal s ON p.entity_id::uuid = s.signal_id
                       JOIN elta.ecg_source_record r ON r.source_record_id=s.source_record_id
                       JOIN elta.ecg_dataset d ON d.dataset_id=r.dataset_id
                       WHERE d.source_name=%s AND r.source_record_key=%s AND s.import_fingerprint=%s""",
                    (dataset_name, source_key, fingerprint),
                )
                provenance = cur.fetchone()[0]
                cur.execute(
                    """SELECT s.storage_uri FROM elta.ecg_signal s
                       JOIN elta.ecg_source_record r ON r.source_record_id=s.source_record_id
                       JOIN elta.ecg_dataset d ON d.dataset_id=r.dataset_id
                       WHERE d.source_name=%s AND r.source_record_key=%s AND s.import_fingerprint=%s
                       LIMIT 1""",
                    (dataset_name, source_key, fingerprint),
                )
                row = cur.fetchone()
                storage_uri = row[0] if row else ""
                cur.execute(
                    """SELECT count(*) FROM elta.ecg_annotation a
                       JOIN elta.ecg_signal s ON s.signal_id=a.signal_id
                       JOIN elta.ecg_source_record r ON r.source_record_id=s.source_record_id
                       JOIN elta.ecg_dataset d ON d.dataset_id=r.dataset_id
                       WHERE d.source_name=%s AND r.source_record_key=%s
                         AND s.import_fingerprint=%s AND a.annotation_level='RECORD'""",
                    (dataset_name, source_key, fingerprint),
                )
                record_level = cur.fetchone()[0]
                cur.execute(
                    """SELECT count(*) FROM elta.ecg_split_membership m
                       JOIN elta.ecg_source_record r ON r.source_record_id=m.source_record_id
                       JOIN elta.ecg_dataset d ON d.dataset_id=r.dataset_id
                       WHERE d.source_name=%s AND r.source_record_key=%s""",
                    (dataset_name, source_key),
                )
                split_rows = cur.fetchone()[0]
                cur.execute(
                    """SELECT r.subject_key FROM elta.ecg_source_record r
                       JOIN elta.ecg_dataset d ON d.dataset_id=r.dataset_id
                       WHERE d.source_name=%s AND r.source_record_key=%s""",
                    (dataset_name, source_key),
                )
                row = cur.fetchone()
                subject_key = row[0] if row else None
                cur.execute(
                    """SELECT sp.split_name, m.subject_key, m.fold_number, m.partition_name
                       FROM elta.ecg_split_membership m
                       JOIN elta.ecg_dataset_split sp ON sp.split_id=m.split_id
                       JOIN elta.ecg_source_record r ON r.source_record_id=m.source_record_id
                       JOIN elta.ecg_dataset d ON d.dataset_id=r.dataset_id
                       WHERE d.source_name=%s AND r.source_record_key=%s
                       LIMIT 1""",
                    (dataset_name, source_key),
                )
                row = cur.fetchone()
                split_info = {
                    "name": row[0], "subject_key": row[1],
                    "fold": row[2], "partition": row[3],
                } if row else {}
        print(json.dumps({"signals": signals, "channels": channels,
                          "annotations": annotations, "provenance": provenance,
                          "record_level": record_level, "split_rows": split_rows,
                          "subject_key": subject_key, "split": split_info,
                          "storage_uri": storage_uri}))
        return 0
    except Exception as exc:
        print(json.dumps({"error": str(exc)}), file=sys.stderr)
        return 1


def clean(dataset_name: str) -> int:
    try:
        with connect() as conn:
            with conn.cursor() as cur:
                cur.execute(
                    """DELETE FROM elta.ecg_processing_run
                       WHERE input_signal_id IN (
                           SELECT s.signal_id FROM elta.ecg_signal s
                           JOIN elta.ecg_source_record r ON r.source_record_id=s.source_record_id
                           JOIN elta.ecg_dataset d ON d.dataset_id=r.dataset_id WHERE d.source_name=%s)
                          OR output_signal_id IN (
                           SELECT s.signal_id FROM elta.ecg_signal s
                           JOIN elta.ecg_source_record r ON r.source_record_id=s.source_record_id
                           JOIN elta.ecg_dataset d ON d.dataset_id=r.dataset_id WHERE d.source_name=%s)""",
                    (dataset_name, dataset_name),
                )
                cur.execute(
                    """DELETE FROM elta.ecg_provenance WHERE entity_id::uuid IN (
                         SELECT s.signal_id FROM elta.ecg_signal s
                         JOIN elta.ecg_source_record r ON r.source_record_id=s.source_record_id
                         JOIN elta.ecg_dataset d ON d.dataset_id=r.dataset_id WHERE d.source_name=%s)""",
                    (dataset_name,),
                )
                cur.execute(
                    """DELETE FROM elta.ecg_annotation WHERE signal_id IN (
                         SELECT s.signal_id FROM elta.ecg_signal s
                         JOIN elta.ecg_source_record r ON r.source_record_id=s.source_record_id
                         JOIN elta.ecg_dataset d ON d.dataset_id=r.dataset_id WHERE d.source_name=%s)""",
                    (dataset_name,),
                )
                cur.execute(
                    """DELETE FROM elta.ecg_channel WHERE signal_id IN (
                         SELECT s.signal_id FROM elta.ecg_signal s
                         JOIN elta.ecg_source_record r ON r.source_record_id=s.source_record_id
                         JOIN elta.ecg_dataset d ON d.dataset_id=r.dataset_id WHERE d.source_name=%s)""",
                    (dataset_name,),
                )
                cur.execute(
                    """DELETE FROM elta.ecg_signal WHERE source_record_id IN (
                         SELECT r.source_record_id FROM elta.ecg_source_record r
                         JOIN elta.ecg_dataset d ON d.dataset_id=r.dataset_id WHERE d.source_name=%s)""",
                    (dataset_name,),
                )
                cur.execute(
                    """DELETE FROM elta.ecg_split_membership WHERE source_record_id IN (
                         SELECT r.source_record_id FROM elta.ecg_source_record r
                         JOIN elta.ecg_dataset d ON d.dataset_id=r.dataset_id WHERE d.source_name=%s)""",
                    (dataset_name,),
                )
                cur.execute(
                    """DELETE FROM elta.ecg_dataset_split WHERE dataset_id IN (
                         SELECT dataset_id FROM elta.ecg_dataset WHERE source_name=%s)""",
                    (dataset_name,),
                )
                cur.execute(
                    """DELETE FROM elta.ecg_source_record WHERE dataset_id IN (
                         SELECT dataset_id FROM elta.ecg_dataset WHERE source_name=%s)""",
                    (dataset_name,),
                )
                cur.execute("DELETE FROM elta.ecg_dataset WHERE source_name=%s", (dataset_name,))
    except Exception as exc:
        print(json.dumps({"error": str(exc)}), file=sys.stderr)
        return 1
    print(json.dumps({"cleaned": dataset_name}))
    return 0


def main() -> int:
    if len(sys.argv) < 2:
        return 2
    if sys.argv[1] == "clean":
        return clean(sys.argv[2])
    if sys.argv[1] == "import":
        return do_import(sys.argv[2])
    if sys.argv[1] == "verify":
        return verify(sys.argv[2], sys.argv[3], sys.argv[4])
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
