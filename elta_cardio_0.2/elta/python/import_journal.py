"""Publication journal for HDF5/PostgreSQL import consistency.

Commands:
  stage <op_id> <signal_id> <source_key> <representation> <final_uri> <fingerprint>
  verified <op_id> <temp_uri> <content_sha256>
  published <op_id>
  registered <op_id>
  failed <op_id> <detail>
  recover <out.json>

Uses PG* environment variables. Never modifies source datasets.
"""
import glob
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


def stage(op_id, signal_id, source_key, representation, final_uri, fingerprint):
    with connect() as conn:
        with conn.cursor() as cur:
            cur.execute(
                """INSERT INTO elta.ecg_import_operation
                   (operation_id, signal_id, source_record_key, representation,
                    final_uri, fingerprint, publication_status)
                   VALUES (%s,%s,%s,%s,%s,%s,'PREPARING')
                   ON CONFLICT (operation_id) DO UPDATE
                     SET publication_status='PREPARING', detail=NULL, finished_at=NULL""",
                (uuid.UUID(op_id), uuid.UUID(signal_id), source_key,
                 representation, final_uri, fingerprint),
            )
    return 0


def update_status(op_id, status, detail=None, extra_sql="", params=()):
    with connect() as conn:
        with conn.cursor() as cur:
            cur.execute(
                f"""UPDATE elta.ecg_import_operation
                    SET publication_status=%s, detail=%s, {extra_sql}
                    WHERE operation_id=%s""",
                (status, detail) + params + (uuid.UUID(op_id),),
            )
    return 0


def recover(out_path):
    with connect() as conn:
        with conn.cursor() as cur:
            cur.execute(
                """SELECT operation_id, final_uri, fingerprint, publication_status
                   FROM elta.ecg_import_operation
                   WHERE publication_status IN ('PREPARING','VERIFIED','PUBLISHED')
                   ORDER BY created_at"""
            )
            rows = cur.fetchall()
            report = []
            for op_id, final_uri, fingerprint, status in rows:
                # Удаляем осиротевшие временные файлы от прерванной публикации.
                for tmp in glob.glob(final_uri + ".tmp.*.h5"):
                    try:
                        os.remove(tmp)
                    except OSError:
                        pass
                cur.execute(
                    """SELECT count(*) FROM elta.ecg_signal
                       WHERE storage_uri=%s AND (%s::text IS NULL OR import_fingerprint=decode(%s::text,'hex'))""",
                    (final_uri, fingerprint, fingerprint),
                )
                registered = cur.fetchone()[0] > 0
                exists = os.path.exists(final_uri)
                if registered and exists:
                    new_status = "REGISTERED"
                    detail = "восстановлено: запись БД и HDF5 согласованы"
                else:
                    new_status = "RECOVERY_REQUIRED"
                    detail = ("нет записи в ecg_signal" if not registered else "") + (
                        ", HDF5 отсутствует" if not exists else ""
                    )
                cur.execute(
                    """UPDATE elta.ecg_import_operation
                       SET publication_status=%s, detail=%s, finished_at=now()
                       WHERE operation_id=%s""",
                    (new_status, detail.strip(", "), op_id),
                )
                report.append({"operation_id": str(op_id), "status": new_status, "detail": detail})
    with open(out_path, "w", encoding="utf-8") as w:
        json.dump({"operations": report}, w, ensure_ascii=False)
    return 0


def main() -> int:
    if len(sys.argv) < 2:
        return 2
    cmd = sys.argv[1]
    if cmd == "stage" and len(sys.argv) >= 8:
        return stage(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5], sys.argv[6], sys.argv[7])
    if cmd == "verified" and len(sys.argv) >= 5:
        return update_status(sys.argv[2], "VERIFIED", sys.argv[4],
                             "temporary_uri=%s, verified_at=now(), content_sha256=%s",
                             (sys.argv[3], sys.argv[4]))
    if cmd == "published" and len(sys.argv) >= 3:
        return update_status(sys.argv[2], "PUBLISHED", None, "published_at=now()")
    if cmd == "registered" and len(sys.argv) >= 3:
        return update_status(sys.argv[2], "REGISTERED", None, "finished_at=now()")
    if cmd == "failed" and len(sys.argv) >= 4:
        return update_status(sys.argv[2], "FAILED", sys.argv[3], "finished_at=now()")
    if cmd == "recover" and len(sys.argv) >= 3:
        return recover(sys.argv[2])
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
