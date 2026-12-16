#include <QtTest>
#include <QTemporaryDir>
#include "adapters/models/model_runners.h"
#include "adapters/storage/json_store.h"

class ModelsTest : public QObject
{
    Q_OBJECT
private slots:
    void test_demo_model_contract()
    {
        EcgRecord r;
        r.signal.nativeFs = 500;
        r.signal.channels = {QVector<float>(5000, 1.0f)};
        DemoModelRunner runner;
        ModelSpec spec;
        spec.format = "demo";
        QString error;
        QVERIFY(runner.load(spec, &error));
        QVERIFY(error.isEmpty());
        const Prediction p = runner.run(r, {});
        QVERIFY(!p.classes.isEmpty());
        QVERIFY(!p.timeline.isEmpty() || !p.attention.isEmpty());
        QVERIFY(!p.attention.isEmpty());
        for (const auto& a : p.attention) QVERIFY(a.sampleEnd > a.sampleStart);
    }

    void test_model_without_attention()
    {
        EcgRecord r;
        r.signal.nativeFs = 500;
        r.signal.channels = {QVector<float>(5000, 1.0f)};
        DemoModelRunner runner;
        ModelSpec spec; spec.format = "demo";
        runner.load(spec, nullptr);
        const Prediction p = runner.run(r, {{"attention", false}});
        QVERIFY(p.attention.isEmpty());
        QVERIFY(p.meta.value("warnings").toStringList().contains("attention_unavailable"));
    }

    void test_registry_roundtrip()
    {
        QTemporaryDir dir;
        QFile manifest(dir.path() + "/m.json");
        QVERIFY(manifest.open(QIODevice::WriteOnly));
        manifest.write("{\"id\":\"m1\",\"name\":\"Model\",\"format\":\"onnx\",\"path\":\"m.onnx\","
                       "\"inputName\":\"input\",\"outputNames\":[\"logits\",\"attention\"],"
                       "\"classLabels\":[\"A\",\"B\"],\"version\":\"v1\"}");
        manifest.close();
        JsonModelRegistry registry(dir.path() + "/registry");
        QVERIFY(registry.add(manifest.fileName()));
        const auto models = registry.models();
        QCOMPARE(models.size(), 1);
        QCOMPARE(models.first().id, QString("m1"));
        QVERIFY(registry.add(manifest.fileName()));
        QCOMPARE(registry.models().size(), 1);
    }

    void test_manifest_validation()
    {
        QTemporaryDir dir;
        QFile f(dir.path() + "/bad.json");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"path\":\"m.onnx\",\"format\":\"onnx\",\"inputName\":\"x\"}");
        f.close();
        ManifestModelRegistry registry;
        QVERIFY(!registry.add(f.fileName()));
    }
};

QObject* createModelsTest() { return new ModelsTest; }
#include "test_models.moc"
