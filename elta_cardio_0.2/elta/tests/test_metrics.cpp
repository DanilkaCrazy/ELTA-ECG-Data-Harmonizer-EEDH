#include <QtTest>
#include "analysis/metrics/evaluation_engine.h"

class MetricsTest : public QObject
{
    Q_OBJECT
private slots:
    void test_reference_mode_skips_unknown()
    {
        EvaluationEngine engine;
        EvaluationInput in;
        for (int i = 0; i < 4; ++i) {
            Prediction p; p.classes << ClassScore{"A", 0.9};
            in.predictions << p;
            in.recordIds << QUuid::createUuid();
        }
        ReferenceLabel a; a.canonicalConcept = "A"; a.status = LabelStatus::Confirmed;
        ReferenceLabel u; u.status = LabelStatus::Unknown;
        in.references = {a, a, a, u};
        const auto metrics = engine.evaluateAgainstReference(in);
        for (const auto& m : metrics)
            if (m.metric == "Accuracy") QVERIFY(std::abs(m.value - 1.0) < 1e-6);
    }

    void test_known_metric_values()
    {
        EvaluationEngine engine;
        EvaluationInput in;
        for (const QString& label : {"A", "A", "B"}) {
            Prediction p; p.classes << ClassScore{label, 0.9};
            in.predictions << p;
            in.recordIds << QUuid::createUuid();
        }
        for (const QString& label : {"A", "A", "A"}) {
            ReferenceLabel r; r.canonicalConcept = label; r.status = LabelStatus::Confirmed;
            in.references << r;
        }
        const auto metrics = engine.evaluateAgainstReference(in);
        for (const auto& m : metrics) {
            if (m.metric == "Accuracy") QVERIFY(std::abs(m.value - 2.0 / 3.0) < 1e-6);
            if (m.metric == "Recall") QVERIFY(std::abs(m.value - 2.0 / 3.0) < 1e-6);
            if (m.metric == "MacroF1") QVERIFY(std::isfinite(m.value));
            if (m.metric == "AUROC") QVERIFY(qIsNaN(m.value)); // нет отрицательных эталонов для класса A
            if (m.metric == "AUPRC") QVERIFY(std::isfinite(m.value));
        }
        QCOMPARE(engine.confusionMatrix().value("A").value("A"), 2);
    }

    void test_agreement_modes_independent()
    {
        EvaluationEngine engine;
        QVector<QVector<QString>> labels(2);
        for (int i = 0; i < 10; ++i) labels[0] << (i < 9 ? "A" : "B");
        for (int i = 0; i < 10; ++i) labels[1] << (i < 9 ? "A" : "C");
        const auto results = engine.evaluateAgreement(labels);
        bool percent = false, kappa = false, metric = false;
        for (const auto& r : results) {
            if (r.method == "FullAgreementPercent" && std::abs(r.value - 90.0) < 1e-6) percent = true;
            if (r.method == "CohenKappa") kappa = true;
            if (r.method == "Accuracy") metric = true;
        }
        QVERIFY(percent);
        QVERIFY(kappa);
        QVERIFY(!metric);
    }

    void test_patient_aware_split()
    {
        EvaluationEngine engine;
        QVector<QUuid> ids{QUuid::createUuid(), QUuid::createUuid(), QUuid::createUuid()};
        QStringList patients{"p1", "p1", "p2"};
        const auto out = engine.patientAwareSplit(ids, patients);
        QCOMPARE(out.size(), 3);
        QCOMPARE(out[0], ids[0]);
        QCOMPARE(out[1], ids[1]);
    }
};

QObject* createMetricsTest() { return new MetricsTest; }
#include "test_metrics.moc"
