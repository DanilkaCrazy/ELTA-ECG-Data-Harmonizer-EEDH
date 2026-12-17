"""Prepare OHDSI CDM DDL templates for PostgreSQL.

Reads the untouched official SQL from vendor/ohdsi and writes generated files
with @cdmDatabaseSchema replaced by the target schema (default: public).
Generated files are derived artifacts; the vendor templates stay untouched.

Usage: python scripts/prepare_cdm_sql.py <vendor_root> <generated_root> [schema]
"""
import pathlib
import sys

TEMPLATE = "@cdmDatabaseSchema"
FILES = ("ddl", "primary_keys", "indices", "constraints")


def main() -> int:
    if len(sys.argv) < 3:
        print("vendor root and output root required", file=sys.stderr)
        return 2
    vendor = pathlib.Path(sys.argv[1])
    output = pathlib.Path(sys.argv[2])
    schema = sys.argv[3] if len(sys.argv) > 3 else "public"
    for version in ("5.5", "5.4"):
        target = output / version
        target.mkdir(parents=True, exist_ok=True)
        source = vendor / version / "postgresql"
        for kind in FILES:
            name = f"OMOPCDM_postgresql_{version}_{kind}.sql"
            text = (source / name).read_text(encoding="utf-8")
            if TEMPLATE not in text:
                print(f"warning: {name} has no {TEMPLATE}", file=sys.stderr)
            (target / name).write_text(text.replace(TEMPLATE, schema), encoding="utf-8")
        # OHDSI 5.4 primary_keys не создаёт UNIQUE на vocabulary, хотя constraints ссылается на него.
        if version == "5.4":
            # Локальное дополнение ELTA поверх официального DDL 5.4:
            # в официальных PK 5.4 нет UNIQUE(vocabulary_id), но constraints ссылается на него.
            # DO-блок делает повторное применение миграции идемпотентным.
            (target / "elta_vocabulary_unique.sql").write_text(
                "DO $$\n"
                "BEGIN\n"
                "    IF NOT EXISTS (\n"
                "        SELECT 1 FROM pg_constraint\n"
                "        WHERE conname = 'unq_vocabulary'\n"
                "          AND conrelid = 'public.vocabulary'::regclass\n"
                "    ) THEN\n"
                f"        ALTER TABLE {schema}.vocabulary ADD CONSTRAINT unq_vocabulary UNIQUE (vocabulary_id);\n"
                "    END IF;\n"
                "END $$;\n",
                encoding="utf-8",
            )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
