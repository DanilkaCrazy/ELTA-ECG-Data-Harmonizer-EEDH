#include <QtTest>
#include <QTemporaryDir>
#include <QProcess>
#include <QJsonDocument>
#include <QJsonObject>
#include "adapters/wfdb/wfdb_adapter.h"
#include "adapters/postgres/elta_persistence.h"
#include "storage/hdf5/hdf5_contract.h"

class PostgresSliceTest : public QObject
{
    Q_OBJECT
private slots:
    void test_real_import_is_transactional_and_idempotent()
    {
#if !defined(ELTA_MITBIH_RECORD)
        QSKIP("MIT-BIH record not available in this build");
#else
        if (!qEnvironmentVariableIsSet("ELTA_TEST_PGDATABASE"))
            QSKIP("ELTA_TEST_PGDATABASE is not set — local PostgreSQL not configured");

        QTemporaryDir dir;
        WfdbAdapter adapter;
        QString error;
        const auto ir = adapter.readRecord(QStringLiteral(ELTA_MITBIH_RECORD), 0, 3600, &error);
        QVERIFY2(!ir.signalList.empty(), qPrintable(error));

        SignalBlock block;
        QVERIFY2(adapter.readSignalBlock(QStringLiteral(ELTA_MITBIH_RECORD), 0, 3600, &block, &error), qPrintable(error));
        const QString raw = dir.path() + "/samples.bin";
        QFile rawFile(raw);
        QVERIFY(rawFile.open(QIODevice::WriteOnly));
        QDataStream ds(&rawFile);
        ds.setByteOrder(QDataStream::LittleEndian);
        ds.setFloatingPointPrecision(QDataStream::SinglePrecision);
        for (float v : block.values) ds << v;
        rawFile.close();

        Hdf5Descriptor h5;
        h5.recordKey = ir.ref.sourceRecordKey;
        h5.dataPath = raw;
        h5.channelCount = ir.signalList[0].channelCount;
        h5.sampleCount = ir.signalList[0].sampleCount;
        h5.nativeFs = ir.signalList[0].nativeFs;
        h5.leadNames = {"MLII", "V5"};
        h5.units = {"mV", "mV"};
        h5.gains = {200, 200};
        h5.adcZero = {1024, 1024};
        h5.availability = {true, true};
        h5.adapterVersion = ir.ref.adapterVersion;
        const QString descriptor = dir.path() + "/h5.json";
        QFile dj(descriptor);
        QVERIFY(dj.open(QIODevice::WriteOnly));
        dj.write(QJsonDocument(h5.toJson()).toJson());
        dj.close();
        const QString h5Path = dir.path() + "/100.h5";
        QProcess writer;
        writer.start("python", {QString(ELTA_TEST_SOURCE_DIR) + "/python/hdf5_writer.py", descriptor, h5Path});
        QVERIFY(writer.waitForFinished(20000));
        QCOMPARE(writer.exitCode(), 0);

        EltaPersistence persistence;
        PersistenceOptions options;
        options.datasetName = "MIT-BIH Arrhythmia";
        options.subjectKey = "patient_100";
        QVERIFY2(persistence.importRecord(ir, options, h5Path, &error), qPrintable(error));

        PersistenceCounts counts;
        QVERIFY2(persistence.verify(options.datasetName, ir.ref.sourceRecordKey,
                                    ir.signalList[0].importFingerprint, &counts, &error), qPrintable(error));
        QCOMPARE(counts.signalCount, 1);
        QCOMPARE(counts.channels, 2);
        QVERIFY(counts.annotations > 0);
        QCOMPARE(counts.provenanceCount, 1);

        QVERIFY2(persistence.importRecord(ir, options, h5Path, &error), qPrintable(error));
        QVERIFY2(persistence.verify(options.datasetName, ir.ref.sourceRecordKey,
                                    ir.signalList[0].importFingerprint, &counts, &error), qPrintable(error));
        QCOMPARE(counts.signalCount, 1);       // повторный импорт не создал дубликат
        QCOMPARE(counts.annotations, 14);      // 14 аннотаций record 100 в первых 10 с
        QCOMPARE(counts.provenanceCount, 1);
#endif
    }
};

QObject* createPostgresSliceTest() { return new PostgresSliceTest; }
#include "test_postgres_slice.moc"
