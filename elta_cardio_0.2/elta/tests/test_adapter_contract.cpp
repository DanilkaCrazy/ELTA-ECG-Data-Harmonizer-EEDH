#include <QtTest>
#include "core/application/IECGDatasetAdapter.h"

class FakeAdapter : public IECGDatasetAdapter
{
public:
    bool canOpen(const QString& source) const override { return source.endsWith(".hea"); }
    DatasetDescriptor inspect(const QString& source, QString* error) override {
        if (error) error->clear();
        DatasetDescriptor d;
        d.sourceName = "MIT-BIH";
        d.adapterId = "wfdb";
        d.adapterVersion = "1.0.0";
        return d;
    }
    EcgIrRecord readRecord(const SourceRecordRef&, QString*) override { return {}; }
    QVector<SourceAnnotation> readAnnotations(const SourceRecordRef&, QString*) override { return {}; }
    QString adapterVersion() const override { return "1.0.0"; }
};

class AdapterContractTest : public QObject
{
    Q_OBJECT
private slots:
    void test_fake_adapter_contract()
    {
        FakeAdapter adapter;
        QVERIFY(adapter.canOpen("100.hea"));
        QVERIFY(!adapter.canOpen("100.csv"));
        QString error;
        const auto descriptor = adapter.inspect("100.hea", &error);
        QCOMPARE(descriptor.sourceName, QString("MIT-BIH"));
        QCOMPARE(adapter.adapterVersion(), QString("1.0.0"));
        QVERIFY(error.isEmpty());
    }

    void test_error_shape()
    {
        AdapterError e;
        e.code = "VALIDATION_ERROR";
        e.message = "Частота дискретизации отсутствует";
        e.details.insert("field", "fs");
        QCOMPARE(e.code, QString("VALIDATION_ERROR"));
        QCOMPARE(e.details.value("field").toString(), QString("fs"));
    }
};

QObject* createAdapterContractTest() { return new AdapterContractTest; }
#include "test_adapter_contract.moc"
