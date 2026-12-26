"""Upgrade-path test: legacy ELTA schema -> 004 -> current 002.

Usage: python test_migration_upgrade.py <migrations_dir>
Uses PGHOST/PGPORT/PGUSER/PGDATABASE/PGPASSWORD environment variables.
The entire test runs in an isolated temporary schema (no new database or
template1 required) and drops that schema at the end.
"""
import json
import os
import sys
import uuid

import psycopg

SCHEMA = "elta_upgrade_test"


def connect():
    return psycopg.connect(
        host=os.environ.get("PGHOST", "localhost"),
        port=os.environ.get("PGPORT", "5432"),
        user=os.environ.get("PGUSER", "postgres"),
        dbname=os.environ.get("PGDATABASE", "elta_test"),
        password=os.environ.get("PGPASSWORD", ""),
        autocommit=True,
    )


def shadow_sql(path: str) -> str:
    with open(path, "r", encoding="utf-8") as f:
        sql = f.read()
    return (sql.replace("elta.", f"{SCHEMA}.")
               .replace("elta_check_split_patient_fold", f"{SCHEMA}_check_split_patient_fold")
               .replace("elta_split_fold_consistency", f"{SCHEMA}_split_fold_consistency"))


def main() -> int:
    if len(sys.argv) < 2:
        print("migrations_dir required", file=sys.stderr)
        return 2
    migrations = sys.argv[1]
    with connect() as conn:
        with conn.cursor() as cur:
            cur.execute(f"DROP SCHEMA IF EXISTS {SCHEMA} CASCADE")
            cur.execute(f"CREATE SCHEMA {SCHEMA}")
            cur.execute(f"SET search_path TO {SCHEMA}, public")

            # Схема до 0a6c470: старый CHECK, без source_payload,
            # с UNIQUE (split_id, subject_key) и без триггера fold.
            cur.execute(shadow_sql(os.path.join(migrations, "legacy", "002_elta_extension_legacy.sql")))
            cur.execute(
                """SELECT count(*) FROM information_schema.columns
                   WHERE table_schema=%s AND table_name='ecg_annotation'
                     AND column_name='source_payload'""",
                (SCHEMA,),
            )
            assert cur.fetchone()[0] == 0, "legacy schema unexpectedly has source_payload"
            cur.execute(
                """SELECT count(*) FROM pg_constraint
                   WHERE conrelid = to_regclass(%s)
                     AND contype='u' AND pg_get_constraintdef(oid) LIKE '%%subject_key%%'""",
                (f"{SCHEMA}.ecg_split_membership",),
            )
            assert cur.fetchone()[0] == 1, "legacy UNIQUE (split_id, subject_key) missing"

            upgrade = shadow_sql(os.path.join(migrations, "004_ecg_annotation_and_split_evolution.sql"))
            cur.execute(upgrade)
            cur.execute(upgrade)  # идемпотентность
            cur.execute(shadow_sql(os.path.join(migrations, "002_elta_extension.sql")))
            cur.execute(shadow_sql(os.path.join(migrations, "005_signal_representation.sql")))
            cur.execute(shadow_sql(os.path.join(migrations, "006_import_publication_journal.sql")))
            cur.execute(shadow_sql(os.path.join(migrations, "006_import_publication_journal.sql")))

            cur.execute(
                """SELECT count(*) FROM information_schema.columns
                   WHERE table_schema=%s AND table_name='ecg_annotation'
                     AND column_name='source_payload' AND data_type='jsonb'""",
                (SCHEMA,),
            )
            assert cur.fetchone()[0] == 1, "source_payload jsonb missing after upgrade"
            cur.execute(
                """SELECT count(*) FROM pg_constraint
                   WHERE conrelid = to_regclass(%s)
                     AND contype='u' AND pg_get_constraintdef(oid) LIKE '%%subject_key%%'""",
                (f"{SCHEMA}.ecg_split_membership",),
            )
            assert cur.fetchone()[0] == 0, "legacy patient UNIQUE still present"
            cur.execute(
                """SELECT count(*) FROM information_schema.columns
                   WHERE table_schema=%s AND table_name='ecg_signal'
                     AND column_name='representation' AND is_nullable='NO'""",
                (SCHEMA,),
            )
            assert cur.fetchone()[0] == 1, "signal representation column missing after upgrade"
            cur.execute(
                """SELECT to_regclass(%s)""", (f"{SCHEMA}.ecg_import_operation",)
            )
            assert cur.fetchone()[0] is not None, "publication journal table missing"
            cur.execute(
                """SELECT count(*) FROM pg_trigger
                   WHERE tgrelid = to_regclass(%s)
                     AND tgname=%s AND NOT tgisinternal""",
                (f"{SCHEMA}.ecg_split_membership", f"{SCHEMA}_split_fold_consistency"),
            )
            assert cur.fetchone()[0] == 1, "fold consistency trigger missing"

            ds = uuid.uuid4()
            r1, r2, r3 = uuid.uuid4(), uuid.uuid4(), uuid.uuid4()
            split = uuid.uuid5(uuid.NAMESPACE_URL, f"{ds}|PTB-XL-official|1.0.3")
            cur.execute(
                f"""INSERT INTO {SCHEMA}.ecg_dataset
                    (dataset_id, source_name, dataset_version, adapter_id, adapter_version, cdm_profile)
                    VALUES (%s,'PTB-XL upgrade','1.0.3','PTBXLAdapter','PTBXLAdapter-1.0.3','5.5')""",
                (ds,),
            )
            for rid in (r1, r2, r3):
                cur.execute(
                    f"""INSERT INTO {SCHEMA}.ecg_source_record
                        (source_record_id, dataset_id, source_record_key, adapter_version,
                         subject_key, source_sha256, source_representation, signal_present)
                        VALUES (%s,%s,%s,'PTBXLAdapter-1.0.3','11031',
                                decode(repeat('ab',32),'hex'),'NATIVE_DIGITAL',TRUE)""",
                    (rid, ds, str(rid)),
                )
            cur.execute(
                f"""INSERT INTO {SCHEMA}.ecg_dataset_split
                    (split_id, dataset_id, split_name, split_version, split_source)
                    VALUES (%s,%s,'PTB-XL-official','1.0.3','ptbxl_database.csv')""",
                (split, ds),
            )
            for rid in (r1, r2):
                cur.execute(
                    f"""INSERT INTO {SCHEMA}.ecg_split_membership
                        (split_id, source_record_id, subject_key, fold_number, partition_name)
                        VALUES (%s,%s,'11031',8,'TRAIN')""",
                    (split, rid),
                )
            cur.execute(
                f"""INSERT INTO {SCHEMA}.ecg_annotation
                    (annotation_id, source_record_id, annotation_level, source_code,
                     source_system, mapping_status, source_payload)
                    VALUES (%s,%s,'RECORD','NORM','PTB-XL/SCP-ECG','UNKNOWN',%s)""",
                (uuid.uuid4(), r1, json.dumps({"value": 0.0})),
            )
            conflict_rejected = False
            try:
                with conn.cursor() as inner:
                    inner.execute(
                        f"""INSERT INTO {SCHEMA}.ecg_split_membership
                            (split_id, source_record_id, subject_key, fold_number, partition_name)
                            VALUES (%s,%s,'11031',7,'TRAIN')""",
                        (split, r3),
                    )
            except psycopg.errors.RaiseException:
                conflict_rejected = True
            assert conflict_rejected, "conflicting fold for one patient was accepted"

        conn.execute(f"DROP SCHEMA {SCHEMA} CASCADE")

    print(json.dumps({"upgrade": "OK", "source_payload": True,
                      "unknown_status": True, "multi_record_fold": True,
                      "conflicting_fold_rejected": True}))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
