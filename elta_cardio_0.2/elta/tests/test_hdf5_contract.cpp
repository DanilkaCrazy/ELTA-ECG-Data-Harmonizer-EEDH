#include <QtTest>
#include <QTemporaryDir>
#include <QProcess>
#include "storage/hdf5/hdf5_contract.h"

class Hdf5ContractTest : public QObject
{
    Q_OBJECT
private slots:
    void test_descriptor_contract()
    {
        Hdf5Descriptor d;
        d.recordKey = "100";
        d.storageUri = "signals/100.h5";
        d.channelCount = 12;
        d.sampleCount = 5000;
        d.nativeFs = 500.0;
        d.leadNames = {"I", "II", "III"};
        d.units = {"mV", "mV", "mV"};
        d.gains = {200, 200, 200};
        d.adcZero = {0, 0, 0};
        d.availability = {true, true, false};
        d.sourceDataset = "Chapman";
        d.adapterVersion = "1.0.0";
        d.representation = "NATIVE_DIGITAL";
        const QJsonObject json = d.toJson();
        QCOMPARE(json.value("channel_count").toInt(), 12);
        QCOMPARE(json.value("signal").toObject().value("sample_representation").toString(),
                 QString("PHYSICAL_FLOAT32"));
        QCOMPARE(json.value("time").toObject().value("axis_order").toString(), QString("channel,sample"));
        QCOMPARE(json.value("channels").toObject().value("availability").toArray().size(), 3);
    }

    void test_python_writer_creates_file()
    {
        QTemporaryDir dir;
        Hdf5Descriptor d;
        d.recordKey = "100";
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
        const QString output = dir.path() + "/100.h5";
        QProcess process;
        process.start("python", {QString(ELTA_TEST_SOURCE_DIR) + "/python/hdf5_writer.py", descriptor, output});
        QVERIFY(process.waitForFinished(20000));
        QCOMPARE(process.exitCode(), 0);
        QVERIFY(QFile::exists(output));
        QVERIFY(QFileInfo(output).size() > 0);
    }
};

QObject* createHdf5ContractTest() { return new Hdf5ContractTest; }
#include "test_hdf5_contract.moc"
