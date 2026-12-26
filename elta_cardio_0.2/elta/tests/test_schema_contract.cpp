#include <QtTest>
#include <QFile>
#include <QDir>
#include <QProcess>
#include "test_registry.h"

class SchemaContractTest : public QObject
{
    Q_OBJECT
private slots:
    void test_official_ddl_used()
    {
        const QString root = QString(ELTA_TEST_SOURCE_DIR);
        QFile f(root + "/migrations/001_omop_cdm55.sql");
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString sql = QString::fromUtf8(f.readAll());
        QVERIFY(sql.contains("\\ir generated/5.5/OMOPCDM_postgresql_5.5_ddl.sql"));
        QVERIFY(QFile::exists(root + "/vendor/ohdsi/5.5/postgresql/OMOPCDM_postgresql_5.5_ddl.sql"));
        QVERIFY(QFile::exists(root + "/vendor/ohdsi/5.4/postgresql/OMOPCDM_postgresql_5.4_ddl.sql"));
        QFile generated(root + "/migrations/generated/5.5/OMOPCDM_postgresql_5.5_ddl.sql");
        QVERIFY(generated.open(QIODevice::ReadOnly));
        const QString prepared = QString::fromUtf8(generated.readAll());
        QVERIFY(prepared.contains("CREATE TABLE public.person"));
        QVERIFY(!prepared.contains("@cdmDatabaseSchema"));
        QVERIFY(QFile::exists(root + "/tests/fixtures/omop_minimal_test_profile.sql"));
    }

    void test_core_ddl_contract()
    {
        const QString path = QString(ELTA_TEST_SOURCE_DIR) + "/migrations/002_elta_extension.sql";
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString sql = QString::fromUtf8(f.readAll());
        QVERIFY(sql.contains("CREATE TABLE IF NOT EXISTS elta.cdm_profile"));
        QVERIFY(sql.contains("CREATE TABLE IF NOT EXISTS elta.ecg_source_record"));
        QVERIFY(sql.contains("CREATE TABLE IF NOT EXISTS elta.ecg_signal"));
        QVERIFY(sql.contains("CREATE TABLE IF NOT EXISTS elta.ecg_channel"));
        QVERIFY(sql.contains("CREATE TABLE IF NOT EXISTS elta.ecg_processing_run"));
        QVERIFY(sql.contains("omop_procedure_occurrence_id BIGINT NULL"));
        QVERIFY(sql.contains("native_fs_hz DOUBLE PRECISION"));
        QVERIFY(sql.contains("sample_representation TEXT NOT NULL"));
        QVERIFY(sql.contains("UNIQUE NULLS NOT DISTINCT"));
        QVERIFY(sql.contains("UNIQUE (source_record_id, import_fingerprint)"));
        QVERIFY(sql.contains("CHECK (channel_index >= 0)"));
        QVERIFY(sql.contains("REFERENCES elta.ecg_dataset"));
    }

    void test_semantics_ddl_contract()
    {
        const QString path = QString(ELTA_TEST_SOURCE_DIR) + "/migrations/002_elta_extension.sql";
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString sql = QString::fromUtf8(f.readAll());
        QVERIFY(sql.contains("elta.ecg_annotation"));
        QVERIFY(sql.contains("elta.ecg_concept_map"));
        QVERIFY(sql.contains("elta.ecg_dataset_split"));
        QVERIFY(sql.contains("elta.ecg_split_membership"));
        QVERIFY(sql.contains("target_standard_concept_id BIGINT"));
        QVERIFY(sql.contains("elta_code TEXT"));
        QVERIFY(sql.contains("snapshot_id UUID REFERENCES elta.terminology_snapshot"));
        QVERIFY(!sql.contains("UNIQUE (split_id, subject_key)"));
        QVERIFY(sql.contains("elta_check_split_patient_fold"));
        QVERIFY(sql.contains("elta_split_fold_consistency"));
        QVERIFY(sql.contains("'TRAIN','VALIDATION','TEST','USER'"));
        QVERIFY(sql.contains("'RECORD','RHYTHM','BEAT','WAVEFORM','EVENT','QUALITY'"));
    }

    void test_cdm_profiles_contract()
    {
        const QString root = QString(ELTA_TEST_SOURCE_DIR) + "/migrations";
        QVERIFY(QFile::exists(root + "/001_omop_cdm55.sql"));
        QVERIFY(QFile::exists(root + "/003_omop_cdm54_compat.sql"));
        QFile f(root + "/003_omop_cdm54_compat.sql");
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString sql54 = QString::fromUtf8(f.readAll());
        QVERIFY(sql54.contains("\\ir generated/5.4/"));
        QVERIFY(sql54.contains("elta_vocabulary_unique.sql"));
        QVERIFY2(QFile::exists(root + "/generated/5.4/elta_vocabulary_unique.sql"),
                 qPrintable(root + "/generated/5.4/elta_vocabulary_unique.sql"));
        QVERIFY(!sql54.contains("COMMENT ON COLUMN"));
    }

    void test_evolution_migration_contract()
    {
        const QString root = QString(ELTA_TEST_SOURCE_DIR) + "/migrations";
        QVERIFY(QFile::exists(root + "/legacy/002_elta_extension_legacy.sql"));
        QFile f(root + "/004_ecg_annotation_and_split_evolution.sql");
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString sql = QString::fromUtf8(f.readAll());
        QVERIFY(sql.contains("ADD COLUMN IF NOT EXISTS source_payload JSONB"));
        QVERIFY(sql.contains("pg_constraint"));
        QVERIFY(sql.contains("'UNKNOWN'"));
        QVERIFY(sql.contains("elta_split_fold_consistency"));
        QFile f5(root + "/005_signal_representation.sql");
        QVERIFY(f5.open(QIODevice::ReadOnly));
        const QString sql5 = QString::fromUtf8(f5.readAll());
        QVERIFY(sql5.contains("ADD COLUMN IF NOT EXISTS representation TEXT"));
        QVERIFY(sql5.contains("ecg_signal_representation_check"));
    }

    void test_legacy_schema_upgrade_on_postgres()
    {
        if (!qEnvironmentVariableIsSet("ELTA_TEST_PGDATABASE")) QSKIP("PostgreSQL not configured");
        QProcess process;
        process.start("python", {QString(ELTA_TEST_SOURCE_DIR) +
                                 "/python/test_migration_upgrade.py",
                                 QString(ELTA_TEST_SOURCE_DIR) + "/migrations"});
        QVERIFY2(process.waitForFinished(60000), "migration upgrade test timed out");
        QCOMPARE(process.exitCode(), 0);
        const QString err = QString::fromUtf8(process.readAllStandardError()).trimmed();
        QVERIFY2(err.isEmpty(), qPrintable(err));
    }
};

QObject* createSchemaContractTest() { return new SchemaContractTest; }
#include "test_schema_contract.moc"
