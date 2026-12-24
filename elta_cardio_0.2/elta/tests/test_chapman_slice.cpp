#include <QtTest>
#include <QTemporaryDir>
#include <QProcess>
#include <QDataStream>
#include <cmath>
#include "adapters/wfdb/wfdb_adapter.h"
#include "adapters/postgres/elta_persistence.h"
#include "storage/hdf5/hdf5_contract.h"

class ChapmanSliceTest : public QObject
{
    Q_OBJECT
private slots:
    void test_real_chapman_wfdb_record()
    {
#if !defined(ELTA_CHAPMAN_RECORD)
        QSKIP("Chapman record not available");
#else
        const QString record = QStringLiteral(ELTA_CHAPMAN_RECORD);
        WfdbAdapter adapter;
        WfdbMetadata meta;
        QString error;
        QVERIFY2(adapter.inspect(record, &meta, &error), qPrintable(error));
        QCOMPARE(meta.fs, 500.0);
        QCOMPARE(meta.channels, 12);
        QVERIFY(meta.samples >= 5000);
        QCOMPARE(meta.leads.value(0), QString("I"));
        QCOMPARE(meta.leads.value(11), QString("V6"));
        QCOMPARE(meta.gains.value(0), 1000.0);
        QCOMPARE(meta.units.value(0), QString("mV"));
        QVERIFY(meta.comments.join("\n").contains("Dx:"));

        SignalBlock block;
        QVERIFY2(adapter.readSignalBlock(record, 0, 5000, &block, &error), qPrintable(error));
        QCOMPARE(block.channels, 12);
        QCOMPARE(block.values.size(), 60000); // [channels, samples]
        for (float v : block.values) QVERIFY(std::isfinite(v));

        QVector<WfdbAnnotationItem> annotations;
        QVERIFY2(adapter.readAnnotations(record, 0, 5000, &annotations, &error), qPrintable(error));
        QVERIFY(annotations.size() >= 3);
        for (const auto& a : annotations) {
            QCOMPARE(a.level, QString("RECORD"));
            QCOMPARE(a.sourceSystem, QString("Chapman-SNOMED-CT"));
            QVERIFY(!a.sample.has_value());
        }

        const auto ir = adapter.readRecord(record, 0, 5000, &error, "Chapman-Shaoxing");
        QVERIFY2(!ir.signalList.empty(), qPrintable(error));
        QVERIFY(!ir.annotations.empty());
        QCOMPARE(toDbString(ir.annotations[0].level), QString("RECORD"));
        QVERIFY(!ir.annotations[0].sampleIndex.has_value());
        QVERIFY(!ir.annotations[0].startSample.has_value());
        QVERIFY(ir.sourceManifest.contains("files"));
        QVERIFY(ir.comments.join("\n").contains("Dx:"));
        QVERIFY(!ir.annotations.empty());
#endif
    }

    void test_chapman_persistence()
    {
#if !defined(ELTA_CHAPMAN_RECORD)
        QSKIP("Chapman record not available");
#else
        if (!qEnvironmentVariableIsSet("ELTA_TEST_PGDATABASE")) QSKIP("PostgreSQL not configured");
        QTemporaryDir dir;
        WfdbAdapter adapter;
        QString error;
        WfdbMetadata meta;
        QVERIFY2(adapter.inspect(QStringLiteral(ELTA_CHAPMAN_RECORD), &meta, &error), qPrintable(error));
        const auto ir = adapter.readRecord(QStringLiteral(ELTA_CHAPMAN_RECORD), 0, 5000, &error, "Chapman-Shaoxing");
        QVERIFY2(!ir.signalList.empty(), qPrintable(error));

        SignalBlock block;
        QVERIFY2(adapter.readSignalBlock(QStringLiteral(ELTA_CHAPMAN_RECORD), 0, 5000, &block, &error), qPrintable(error));
        const QString raw = dir.path() + "/chapman.bin";
        QFile f(raw);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QDataStream ds(&f);
        ds.setByteOrder(QDataStream::LittleEndian);
        ds.setFloatingPointPrecision(QDataStream::SinglePrecision);
        for (float v : block.values) ds << v;
        f.close();

        Hdf5Descriptor h5;
        h5.recordKey = ir.ref.sourceRecordKey;
        h5.dataPath = raw;
        h5.channelCount = 12;
        h5.sampleCount = 5000;
        h5.nativeFs = 500.0;
        h5.leadNames = meta.leads;
        h5.units = meta.units;
        h5.gains = meta.gains;
        h5.adcZero = meta.adcZero;
        h5.availability = QVector<bool>(meta.channels, true);
        h5.adapterVersion = adapter.adapterVersion();
        const QString descriptor = dir.path() + "/h5.json";
        QFile dj(descriptor);
        QVERIFY(dj.open(QIODevice::WriteOnly));
        dj.write(QJsonDocument(h5.toJson()).toJson());
        dj.close();
        const QString h5Path = dir.path() + "/JS00001.h5";
        QProcess writer;
        writer.start("python", {QString(ELTA_TEST_SOURCE_DIR) + "/python/hdf5_writer.py", descriptor, h5Path});
        QVERIFY(writer.waitForFinished(30000));
        QCOMPARE(writer.exitCode(), 0);

        const QString metaJson = dir.path() + "/h5meta.json";
        QProcess inspector;
        inspector.start("python", {QString(ELTA_TEST_SOURCE_DIR) + "/python/hdf5_inspect.py", h5Path, metaJson});
        QVERIFY(inspector.waitForFinished(20000));
        QCOMPARE(inspector.exitCode(), 0);
        QFile mf(metaJson);
        QVERIFY(mf.open(QIODevice::ReadOnly));
        const QJsonObject h5meta = QJsonDocument::fromJson(mf.readAll()).object();
        QStringList storedLeads;
        for (const auto& v : h5meta.value("leads").toArray()) storedLeads << v.toString();
        QCOMPARE(storedLeads, meta.leads);
        QCOMPARE(h5meta.value("fs").toDouble(), 500.0);

        EltaPersistence persistence;
        QVERIFY2(persistence.clean("Chapman-Shaoxing", &error), qPrintable(error));
        PersistenceOptions options;
        options.datasetName = "Chapman-Shaoxing";
        options.subjectKey = "chapman_JS00001";
        QVERIFY2(persistence.importRecord(ir, options, h5Path, &error), qPrintable(error));
        PersistenceCounts counts;
        QVERIFY2(persistence.verify(options.datasetName, ir.ref.sourceRecordKey,
                                    ir.signalList[0].importFingerprint, &counts, &error), qPrintable(error));
        QCOMPARE(counts.signalCount, 1);
        QCOMPARE(counts.channels, 12);
        QVERIFY(counts.annotations >= 3);
        QCOMPARE(counts.recordLevelAnnotations, 3);
        QCOMPARE(counts.provenanceCount, 1);
        QVERIFY(QFile::exists(counts.storageUri));
#endif
    }
};

QObject* createChapmanSliceTest() { return new ChapmanSliceTest; }
#include "test_chapman_slice.moc"
