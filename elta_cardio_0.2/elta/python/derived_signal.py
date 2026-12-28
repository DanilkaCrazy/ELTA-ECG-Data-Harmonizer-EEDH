"""Register a derived signal + ecg_processing_run in one PostgreSQL transaction.

Usage: python derived_signal.py register <descriptor.json>
Descriptor fields:
  input_signal_id, storage_uri, channel_count, sample_count, native_fs_hz,
  import_fingerprint (hex), operation, parameters (object), adapter_id,
  adapter_version, algorithm_version, operation_id (optional)
"""
import hashlib
import json
import sys
import uuid

import psycopg


def connect():
    return psycopg.connect(
        host=__import__("os").environ.get("PGHOST", "localhost"),
        port=__import__("os").environ.get("PGPORT", "5432"),
        user=__import__("os").environ.get("PGUSER", "postgres"),
        dbname=__import__("os").environ.get("PGDATABASE", "elta_test"),
        password=__import__("os").environ.get("PGPASSWORD", ""),
    )


def register(path: str) -> int:
    with open(path, "r", encoding="utf-8") as f:
        d = json.load(f)
    params = json.dumps(d.get("parameters", {}), sort_keys=True, ensure_ascii=False)
    input_id = uuid.UUID(d["input_signal_id"])
    fingerprint = bytes.fromhex(d["import_fingerprint"])
    signal_id = uuid.uuid5(uuid.NAMESPACE_URL, "|".join([
        str(input_id), d["operation"], d["algorithm_version"], params, d["storage_uri"],
    ]))
    run_id = uuid.uuid5(uuid.NAMESPACE_URL, f"run|{signal_id}|{input_id}")

    try:
        with connect() as conn:
            with conn.cursor() as cur:
                cur.execute(
                    """SELECT source_record_id, channel_count, sample_count
                       FROM elta.ecg_signal WHERE signal_id=%s""",
                    (input_id,),
                )
                row = cur.fetchone()
                if row is None:
                    raise RuntimeError("input signal not found: " + d["input_signal_id"])
                source_record_id = row[0]

                cur.execute(
                    """INSERT INTO elta.ecg_signal
                       (signal_id, source_record_id, storage_uri, storage_format, schema_version,
                        channel_count, sample_count, native_fs_hz, representation,
                        sample_representation, origin, axis_order, import_fingerprint)
                       VALUES (%s,%s,%s,'HDF5',1,%s,%s,%s,'derived','PHYSICAL_FLOAT32',
                               'DERIVED','channel,sample',%s)
                       ON CONFLICT (source_record_id, import_fingerprint) DO NOTHING""",
                    (signal_id, source_record_id, d["storage_uri"],
                     int(d["channel_count"]), int(d["sample_count"]), d.get("native_fs_hz"),
                     fingerprint),
                )
                cur.execute(
                    "SELECT signal_id FROM elta.ecg_signal WHERE source_record_id=%s AND import_fingerprint=%s",
                    (source_record_id, fingerprint),
                )
                actual_id = cur.fetchone()[0]

                cur.execute(
                    """INSERT INTO elta.ecg_processing_run
                       (run_id, input_signal_id, output_signal_id, operation,
                        parameters, adapter_version, algorithm_version)
                       VALUES (%s,%s,%s,%s,%s,%s,%s)
                       ON CONFLICT (run_id) DO UPDATE
                         SET output_signal_id=EXCLUDED.output_signal_id,
                             parameters=EXCLUDED.parameters""",
                    (run_id, input_id, actual_id, d["operation"], params,
                     d.get("adapter_version", "ELTAProcessing"), d["algorithm_version"]),
                )

                leads = d.get("channels") or []
                if leads:
                    cur.execute(
                        """INSERT INTO elta.ecg_channel
                           (channel_id, signal_id, channel_index, source_name, canonical_lead,
                            unit, gain, adc_zero, availability, provenance_type)
                           SELECT gen_random_uuid(), %s,
                                  row_number() OVER (ORDER BY array_position(%s::text[], canonical_lead)) - 1,
                                  source_name, canonical_lead, unit, gain, adc_zero, availability, 'DERIVED'
                           FROM elta.ecg_channel
                           WHERE signal_id=%s AND canonical_lead = ANY(%s::text[])
                           ON CONFLICT (signal_id, channel_index) DO NOTHING""",
                        (actual_id, leads, input_id, leads),
                    )
                else:
                    cur.execute(
                        """INSERT INTO elta.ecg_channel
                           (channel_id, signal_id, channel_index, source_name, canonical_lead,
                            unit, gain, adc_zero, availability, provenance_type)
                           SELECT gen_random_uuid(), %s, channel_index, source_name, canonical_lead,
                                  unit, gain, adc_zero, availability, 'DERIVED'
                           FROM elta.ecg_channel WHERE signal_id=%s
                           ON CONFLICT (signal_id, channel_index) DO NOTHING""",
                        (actual_id, input_id),
                    )

                prov_id = uuid.uuid5(
                    uuid.NAMESPACE_URL,
                    f"{actual_id}|{d.get('adapter_id', 'ELTAProcessing')}|{d.get('adapter_version', '')}|{d['storage_uri']}",
                )
                history = {
                    "operation": d["operation"],
                    "algorithm_version": d["algorithm_version"],
                    "parameters": d.get("parameters", {}),
                    "input_signal_id": str(input_id),
                    "processing_run_id": str(run_id),
                    "content_sha256": d.get("content_sha256", ""),
                }
                cur.execute(
                    """INSERT INTO elta.ecg_provenance
                       (provenance_id, entity_type, entity_id, source_uri, adapter_id,
                        adapter_version, cdm_profile, recorded_at, history)
                       VALUES (%s,'ECG_SIGNAL',%s,%s,%s,%s,'5.5',now(),%s)
                       ON CONFLICT (provenance_id) DO NOTHING""",
                    (prov_id, str(actual_id), d["storage_uri"],
                     d.get("adapter_id", "ELTAProcessing"),
                     d.get("adapter_version", "ELTAProcessing-1.0.0"),
                     json.dumps(history, ensure_ascii=False)),
                )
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
    print(json.dumps({"signal_id": str(actual_id), "run_id": str(run_id)}))
    return 0


def main() -> int:
    if len(sys.argv) < 3 or sys.argv[1] != "register":
        return 2
    return register(sys.argv[2])


if __name__ == "__main__":
    raise SystemExit(main())
