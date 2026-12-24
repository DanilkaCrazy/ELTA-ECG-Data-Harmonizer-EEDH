#include <QtTest>
#include <QTemporaryDir>
#include <QProcess>
#include <QDataStream>
#include <cmath>
#include "adapters/ptbxl/ptbxl_adapter.h"
#include "adapters/postgres/elta_persistence.h"
#include "storage/hdf5/hdf5_contract.h"

class PtbxlSliceTest : public QObject
{
    Q_OBJECT
private slots:
    void test_metadata_and_database_integrity()
    {
#if !defined(ELTA_PTBXL_ROOT)
        QSKIP("PTB-XL 1.0.3 not available");
#else
        PtbxlAdapter adapter;
        QString error;
        PtbxlMetadata meta;
        QVERIFY2(adapter.readMetadata(QStringLiteral(ELTA_PTBXL_ROOT), 1, &meta, &error), qPrintable(error));
        QCOMPARE(meta.ecgId, 1);
        QCOMPARE(meta.patientId, 15709);
        QCOMPARE(meta.fold, 3);
        QCOMPARE(meta.codes.size(), 3);
        QCOMPARE(meta.codes[0].code, QString("NORM"));
        QCOMPARE(meta.codes[0].value, 100.0);
        QCOMPARE(meta.codes[1].value, 0.0);

        QJsonObject report;
        QVERIFY2(adapter.validateDatabase(QStringLiteral(ELTA_PTBXL_ROOT), &report, &error), qPrintable(error));
        QCOMPARE(report.value("total").toInt(), 21799);
        QCOMPARE(report.value("unique_ecg_ids").toInt(), 21799);
        QCOMPARE(report.value("duplicates").toInt(), 0);
#endif
    }

    void test_signal_hr_and_lr_are_distinct_representations()
    {
#if !defined(ELTA_PTBXL_ROOT)
        QSKIP("PTB-XL 1.0.3 not available");
#else
        PtbxlAdapter adapter;
        QString error;
        const auto hr = adapter.buildRecord(QStringLiteral(ELTA_PTBXL_ROOT), 1, "hr", 0, 5000, &error);
        QVERIFY2(!hr.signalList.empty(), qPrintable(error));
        QCOMPARE(*hr.signalList[0].nativeFs, 500.0);
        QCOMPARE(hr.signalList[0].sampleCount, 5000);
        QCOMPARE(hr.channels.size(), std::size_t(12));
        QCOMPARE(hr.channels[0].canonicalLead, QString("I"));
        QCOMPARE(hr.channels[11].canonicalLead, QString("V6"));
        QVERIFY(!hr.annotations.empty());
        QCOMPARE(toDbString(hr.annotations[0].level), QString("RECORD"));
        QCOMPARE(hr.annotations[0].status, MappingStatus::Unmapped); // NORM=100
        QCOMPARE(hr.annotations[1].status, MappingStatus::UnknownStatus);  // value=0
        QVERIFY(hr.split.has_value());
        QCOMPARE(hr.membership->fold, 3);
        QCOMPARE(hr.membership->partition, QString("TRAIN"));
        QCOMPARE(hr.membership->subjectKey, QString("15709"));

        const auto lr = adapter.buildRecord(QStringLiteral(ELTA_PTBXL_ROOT), 1, "lr", 0, 1000, &error);
        QVERIFY2(!lr.signalList.empty(), qPrintable(error));
        QCOMPARE(*lr.signalList[0].nativeFs, 100.0);
        QVERIFY(hr.signalList[0].importFingerprint != lr.signalList[0].importFingerprint);
        QVERIFY(hr.sourceManifest.value("files").toObject().contains("ptbxl_database.csv"));
#endif
    }

    void test_patient_multiple_records_and_persistence()
    {
#if !defined(ELTA_PTBXL_ROOT)
        QSKIP("PTB-XL 1.0.3 not available");
#else
        if (!qEnvironmentVariableIsSet("ELTA_TEST_PGDATABASE")) QSKIP("PostgreSQL not configured");
        PtbxlAdapter adapter;
        EltaPersistence persistence;
        QString error;
        QVERIFY2(persistence.clean("PTB-XL", &error), qPrintable(error));
        PersistenceOptions options;
        options.datasetName = "PTB-XL";
        options.datasetVersion = "1.0.3";

        QTemporaryDir dir;
        for (int ecgId : {12, 200}) {
            const auto ir = adapter.buildRecord(QStringLiteral(ELTA_PTBXL_ROOT), ecgId, "hr", 0, 5000, &error);
            QVERIFY2(!ir.signalList.empty(), qPrintable(error));
            QCOMPARE(ir.membership->fold, 8);
            QCOMPARE(ir.membership->subjectKey, QString("11031"));
            const QString h5 = dir.path() + "/" + QString::number(ecgId) + ".h5";
            QVERIFY2(persistence.importRecord(ir, options, h5, &error), qPrintable(error));
            PersistenceCounts counts;
            QVERIFY2(persistence.verify("PTB-XL", QString::number(ecgId),
                                        ir.signalList[0].importFingerprint, &counts, &error), qPrintable(error));
            QCOMPARE(counts.signalCount, 1);
            QCOMPARE(counts.channels, 12);
            QCOMPARE(counts.splitRows, 1);
            QVERIFY(counts.recordLevelAnnotations >= 1);
        }
#endif
    }
};

QObject* createPtbxlSliceTest() { return new PtbxlSliceTest; }
#include "test_ptbxl_slice.moc"
