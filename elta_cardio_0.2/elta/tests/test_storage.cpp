#include <QtTest>
#include <QTemporaryDir>
#include "adapters/storage/json_store.h"
#include "adapters/demo/demo_provider.h"

class StorageTest : public QObject
{
    Q_OBJECT
private slots:
    void test_experiment_roundtrip()
    {
        QTemporaryDir dir;
        JsonExperimentStore store(dir.path());
        Experiment e;
        e.name = "run-1";
        e.modelId = "demo";
        e.version = "v1";
        e.recordIds << QUuid::createUuid();
        Prediction p;
        p.modelId = "demo";
        p.classes << ClassScore{"AF", 0.7} << ClassScore{"N", 0.3};
        QVERIFY(store.save(e, {p}));
        const auto loaded = store.load(e.id);
        QCOMPARE(loaded.first.id, e.id);
        QCOMPARE(loaded.first.name, QString("run-1"));
        QCOMPARE(loaded.second.size(), 1);
        QCOMPARE(loaded.second.first().classes.size(), 2);
    }

    void test_atomic_no_corruption()
    {
        QTemporaryDir dir;
        JsonExperimentStore store(dir.path());
        Experiment e;
        e.name = "atomic";
        e.version = "v1";
        QVERIFY(store.save(e, {}));
        QFile f(dir.path() + "/" + e.id.toString(QUuid::WithoutBraces) + ".json");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{broken");
        f.close();
        QVERIFY(store.save(e, {}));
        QCOMPARE(store.load(e.id).first.name, QString("atomic"));
    }

    void test_model_registry_rejects_bad_manifest()
    {
        QTemporaryDir dir;
        QFile f(dir.path() + "/bad.json");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"path\":\"x.onnx\",\"format\":\"onnx\"}");
        f.close();
        JsonModelRegistry registry;
        QVERIFY(!registry.add(f.fileName()));
    }

    void test_demo_provider_shape()
    {
        DemoRecordRepository repo;
        const auto records = repo.records();
        QVERIFY(records.size() >= 12);
        QCOMPARE(records.first().signal.channels.size(), 12);
        QCOMPARE(records.first().duration(), 10.0);
    }
};

QObject* createStorageTest() { return new StorageTest; }
#include "test_storage.moc"
