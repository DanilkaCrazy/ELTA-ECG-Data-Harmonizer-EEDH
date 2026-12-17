#include <QtTest>
#include <QTemporaryDir>
#include <QProcess>
#include <QDataStream>
#include <cmath>
#include "storage/hdf5/hdf5_contract.h"

class Hdf5ContractTest : public QObject
{
    Q_OBJECT
private slots:
    void test_descriptor_contract()
    {
        Hdf5Descriptor d;
        d.recordKey = "100";
        d.channelCount = 12;
        d.sampleCount = 5000;
        d.nativeFs = 500.0;
        d.startTime = "2026-12-17T07:00:00+03:00";
        const QJsonObject json = d.toJson();
        QCOMPARE(json.value("channel_count").toInt(), 12);
        QCOMPARE(json.value("signal").toObject().value("sample_representation").toString(),
                 QString("PHYSICAL_FLOAT32"));
        QCOMPARE(json.value("start_time").toString(), d.startTime);
        QCOMPARE(json.value("time").toObject().value("axis_order").toString(), QString("channel,sample"));
    }

    void test_roundtrip_keeps_real_samples()
    {
        QTemporaryDir dir;
        const QString raw = dir.path() + "/samples.bin";
        QVector<float> source;
        for (int i = 0; i < 200; ++i) source << 0.125f * float(i) - 3.0f;
        QFile rawFile(raw);
        QVERIFY(rawFile.open(QIODevice::WriteOnly));
        QDataStream out(&rawFile);
        out.setByteOrder(QDataStream::LittleEndian);
        out.setFloatingPointPrecision(QDataStream::SinglePrecision);
        for (float v : source) out << v;
        rawFile.close();

        Hdf5Descriptor d;
        d.recordKey = "100";
        d.dataPath = raw;
        d.startTime = "2026-12-17T07:00:00+03:00";
        d.channelCount = 2;
        d.sampleCount = 100;
        d.nativeFs = 250.0;
        d.leadNames = {"II", "V1"};
        d.units = {"mV", "mV"};
        d.gains = {200, 200};
        d.adcZero = {0, 0};
        d.availability = {true, true};
        const QString descriptor = dir.path() + "/descriptor.json";
        QFile f(descriptor);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(d.toJson()).toJson());
        f.close();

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

        QFile backFile(back);
        QVERIFY(backFile.open(QIODevice::ReadOnly));
        QDataStream in(&backFile);
        in.setByteOrder(QDataStream::LittleEndian);
        in.setFloatingPointPrecision(QDataStream::SinglePrecision);
        for (float expected : source) {
            float actual = 0.0f;
            in >> actual;
            QVERIFY(std::abs(actual - expected) < 1e-5f);
        }
    }

    void test_shape_mismatch_rejected()
    {
        QTemporaryDir dir;
        const QString raw = dir.path() + "/bad.bin";
        QFile f(raw);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(4 * 10, '\0'));
        f.close();
        Hdf5Descriptor d;
        d.dataPath = raw;
        d.channelCount = 2;
        d.sampleCount = 100;
        d.nativeFs = 250.0;
        const QString descriptor = dir.path() + "/d.json";
        QFile jf(descriptor);
        QVERIFY(jf.open(QIODevice::WriteOnly));
        jf.write(QJsonDocument(d.toJson()).toJson());
        jf.close();
        QProcess writer;
        writer.start("python", {QString(ELTA_TEST_SOURCE_DIR) + "/python/hdf5_writer.py", descriptor, dir.path() + "/bad.h5"});
        QVERIFY(writer.waitForFinished(20000));
        QVERIFY(writer.exitCode() != 0);
    }
};

QObject* createHdf5ContractTest() { return new Hdf5ContractTest; }
#include "test_hdf5_contract.moc"
