#include <QtTest>
#include <QTemporaryDir>
#include <QProcess>
#include <QDataStream>
#include <cmath>
#include "adapters/wfdb/wfdb_adapter.h"
#include "storage/hdf5/hdf5_contract.h"

class MitbihSliceTest : public QObject
{
    Q_OBJECT
private slots:
    void test_real_header_and_block()
    {
#ifdef ELTA_MITBIH_RECORD
        const QString record = QStringLiteral(ELTA_MITBIH_RECORD);
        WfdbAdapter adapter;
        WfdbMetadata meta;
        QString error;
        QVERIFY2(adapter.inspect(record, &meta, &error), qPrintable(error));
        QCOMPARE(meta.fs, 360.0);
        QCOMPARE(meta.channels, 2);
        QVERIFY(meta.samples >= 650000);
        QCOMPARE(meta.leads, QStringList({"MLII", "V5"}));
        QCOMPARE(meta.gains.value(0), 200.0);
        QCOMPARE(meta.units.value(0), QString("mV"));

        SignalBlock block;
        QVERIFY2(adapter.readSignalBlock(record, 0, 3600, &block, &error), qPrintable(error));
        QCOMPARE(block.channels, 2);
        QCOMPARE(block.values.size(), 7200); // [channels, samples]
        QVERIFY(std::abs(block.values[0] - (-0.145f)) < 1e-3f);
        QVERIFY(std::isfinite(block.values[3600]));

        QVector<WfdbAnnotationItem> annotations;
        QVERIFY2(adapter.readAnnotations(record, 0, 3600, &annotations, &error), qPrintable(error));
        QVERIFY(!annotations.isEmpty());
        QCOMPARE(annotations.first().sample.value(), qint64(18));
        QCOMPARE(annotations.first().symbol, QString("+"));
        QCOMPARE(annotations.first().level, QString("RHYTHM")); // '+' — маркер ритма, не сокращение
        bool foundBeat = false;
        for (const auto& a : annotations)
            if (a.symbol == "N") { QCOMPARE(a.level, QString("BEAT")); foundBeat = true; break; }
        QVERIFY(foundBeat);
#else
        QSKIP("MIT-BIH record not available in this build");
#endif
    }

    void test_header_change_changes_manifest()
    {
#ifdef ELTA_MITBIH_RECORD
        QTemporaryDir dir;
        WfdbAdapter adapter;
        QString error;
        const auto before = adapter.readRecord(QStringLiteral(ELTA_MITBIH_RECORD), 0, 3600, &error);
        QVERIFY2(!before.signalList.empty(), qPrintable(error));
        for (const auto& ext : {"hea", "dat", "atr"})
            QVERIFY(QFile::copy(QStringLiteral(ELTA_MITBIH_RECORD) + "." + ext, dir.path() + "/100." + ext));
        QFile hea(dir.path() + "/100.hea");
        QVERIFY(hea.open(QIODevice::Append));
        hea.write("\n# modified header for manifest test\n");
        hea.close();
        const auto after = adapter.readRecord(dir.path() + "/100", 0, 3600, &error);
        QVERIFY2(!after.signalList.empty(), qPrintable(error));
        QVERIFY(before.ref.sourceSha256 != after.ref.sourceSha256);
        QVERIFY(before.signalList[0].importFingerprint != after.signalList[0].importFingerprint);
#else
        QSKIP("MIT-BIH record not available");
#endif
    }

    void test_absolute_annotation_coordinates()
    {
#ifdef ELTA_MITBIH_RECORD
        WfdbAdapter adapter;
        QString error;
        const auto ir = adapter.readRecord(QStringLiteral(ELTA_MITBIH_RECORD), 100000, 103600, &error);
        QVERIFY2(!ir.signalList.empty(), qPrintable(error));
        QVERIFY(!ir.annotations.empty());
        for (const auto& a : ir.annotations) {
            QVERIFY(a.sampleIndex.value() >= 100000); // координата исходной записи, не фрагмента
            QCOMPARE(a.startSample.value(), 100000);
        }
#else
        QSKIP("MIT-BIH record not available in this build");
#endif
    }

    void test_ecg_ir_from_real_record()
    {
#ifdef ELTA_MITBIH_RECORD
        WfdbAdapter adapter;
        QString error;
        const auto record = adapter.readRecord(QStringLiteral(ELTA_MITBIH_RECORD), 0, 3600, &error);
        QVERIFY2(!record.signalList.empty(), qPrintable(error));
        QCOMPARE(record.signalList[0].channelCount, 2);
        QCOMPARE(*record.signalList[0].nativeFs, 360.0);
        QCOMPARE(record.channels.size(), std::size_t(2));
        QVERIFY(!record.annotations.empty());
        QCOMPARE(toDbString(record.annotations[0].level), QString("RHYTHM"));
        const auto again = adapter.readRecord(QStringLiteral(ELTA_MITBIH_RECORD), 0, 3600, &error);
        QCOMPARE(record.signalList[0].importFingerprint, again.signalList[0].importFingerprint);
#else
        QSKIP("MIT-BIH record not available in this build");
#endif
    }

    void test_real_signal_hdf5_roundtrip()
    {
#ifdef ELTA_MITBIH_RECORD
        QTemporaryDir dir;
        WfdbAdapter adapter;
        SignalBlock block;
        QString error;
        QVERIFY2(adapter.readSignalBlock(QStringLiteral(ELTA_MITBIH_RECORD), 0, 3600, &block, &error), qPrintable(error));
        const QString raw = dir.path() + "/mit.bin";
        QFile f(raw);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QDataStream out(&f);
        out.setByteOrder(QDataStream::LittleEndian);
        out.setFloatingPointPrecision(QDataStream::SinglePrecision);
        for (float v : block.values) out << v;
        f.close();

        Hdf5Descriptor d;
        d.recordKey = "100";
        d.dataPath = raw;
        d.channelCount = 2;
        d.sampleCount = 3600;
        d.nativeFs = 360.0;
        d.leadNames = {"MLII", "V5"};
        d.units = {"mV", "mV"};
        d.gains = {200, 200};
        d.adcZero = {1024, 1024};
        d.availability = {true, true};
        d.adapterVersion = WfdbAdapter::adapterVersion();
        d.representation = "NATIVE_DIGITAL";
        const QString descriptor = dir.path() + "/d.json";
        QFile dj(descriptor);
        QVERIFY(dj.open(QIODevice::WriteOnly));
        dj.write(QJsonDocument(d.toJson()).toJson());
        dj.close();
        const QString h5 = dir.path() + "/100.h5";
        QProcess writer;
        writer.start("python", {QString(ELTA_TEST_SOURCE_DIR) + "/python/hdf5_writer.py", descriptor, h5});
        QVERIFY(writer.waitForFinished(20000));
        QCOMPARE(writer.exitCode(), 0);

        const QString back = dir.path() + "/back.bin";
        QProcess reader;
        reader.start("python", {QString(ELTA_TEST_SOURCE_DIR) + "/python/hdf5_reader.py", h5, back});
        QVERIFY(reader.waitForFinished(20000));
        QCOMPARE(reader.exitCode(), 0);
        QFile bf(back);
        QVERIFY(bf.open(QIODevice::ReadOnly));
        QDataStream in(&bf);
        in.setByteOrder(QDataStream::LittleEndian);
        in.setFloatingPointPrecision(QDataStream::SinglePrecision);
        for (float expected : block.values) {
            float actual = 0.0f;
            in >> actual;
            QVERIFY(std::abs(actual - expected) <= 1e-6f);
        }
#else
        QSKIP("MIT-BIH record not available in this build");
#endif
    }
};

QObject* createMitbihSliceTest() { return new MitbihSliceTest; }
#include "test_mitbih_slice.moc"
