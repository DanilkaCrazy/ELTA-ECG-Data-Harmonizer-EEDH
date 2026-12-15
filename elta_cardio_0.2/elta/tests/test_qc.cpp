#include <QtTest>
#include "analysis/qc/qc_engine.h"

class QcTest : public QObject
{
    Q_OBJECT
private slots:
    void test_unknown_gain_no_calibration()
    {
        EcgRecord r;
        r.sourcePath = "demo://x";
        r.signal.nativeFs = 250;
        r.signal.channels = {QVector<float>(10, 1.0f)};
        r.channels.resize(1);
        r.channels[0].gain = qSNaN();
        QcEngine engine;
        const auto report = engine.evaluate(r, QcProfile::RhythmAnalysis);
        bool found = false;
        for (const auto& x : report.results)
            if (x.rule == "GAIN_UNKNOWN" && x.status == "WARNING") found = true;
        QVERIFY(found);
        QVERIFY(std::isnan(calibrate(100.0, r.channels[0].gain, 0.0)));
    }

    void test_profile_specific_fitness()
    {
        EcgRecord r;
        r.sourcePath = "demo://x";
        r.signal.nativeFs = 250;
        r.signal.channels = {QVector<float>(10, 1.0f), QVector<float>(10, 1.0f)};
        r.channels.resize(2);
        r.channels[0].gain = 200; r.channels[0].unit = "мВ";
        r.channels[1].gain = 200; r.channels[1].unit = "мВ";
        QcEngine engine;
        const QcReport rhythm = engine.evaluate(r, QcProfile::RhythmAnalysis);
        const QcReport twelve = engine.evaluate(r, QcProfile::TwelveLeadAnalysis);
        QVERIFY(engine.fitFor(rhythm, QcProfile::RhythmAnalysis));
        QVERIFY(!engine.fitFor(twelve, QcProfile::TwelveLeadAnalysis));
    }

    void test_nonfinite_warning()
    {
        EcgRecord r;
        r.sourcePath = "demo://x";
        r.signal.nativeFs = 250;
        r.signal.channels = {QVector<float>(10, qSNaN())};
        r.channels.resize(1);
        QcEngine engine;
        const auto report = engine.evaluate(r, QcProfile::RhythmAnalysis);
        bool found = false;
        for (const auto& x : report.results)
            if (x.rule == "NONFINITE_VALUES" && (x.status == "WARNING" || x.status == "ERROR")) found = true;
        QVERIFY(found);
    }

    void test_qt_unavailable_contract()
    {
        double value = 0.0;
        QCOMPARE(qtMeasurement(nullptr, &value), kUnavailable);
        QCOMPARE(value, 0.0);
    }
};

QObject* createQcTest() { return new QcTest; }
#include "test_qc.moc"
