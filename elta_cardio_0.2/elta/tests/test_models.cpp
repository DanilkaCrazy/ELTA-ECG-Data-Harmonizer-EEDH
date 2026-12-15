#include <QtTest>
#include <QTemporaryDir>
#include "adapters/models/model_runners.h"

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
