#include <QtTest>
#include "analysis/signal/signal_analyzer.h"

class SignalTest : public QObject
{
    Q_OBJECT
private slots:
    void test_r_peaks_on_synthetic()
    {
        EcgRecord r;
        r.sourcePath = "demo://synthetic";
        r.signal.nativeFs = 250;
        r.signal.channels = {QVector<float>(2500, 0.0f)};
        for (int s = 250; s < 2500; s += 250) r.signal.channels[0][s] = 1.5f;
        r.channels.resize(1);
        r.channels[0].gain = 200; r.channels[0].unit = "мВ";
        SignalAnalyzer analyzer;
        const auto result = analyzer.analyze(r);
        QVERIFY(result.rPeaks.size() >= 8 && result.rPeaks.size() <= 10);
        for (const auto& p : result.rPeaks) {
            const int expected = ((p.sample + 125) / 250) * 250;
            QVERIFY(std::abs(p.sample - expected) <= 3);
        }
    }

    void test_rr_and_hr()
    {
        EcgRecord r;
        r.sourcePath = "demo://synthetic";
        r.signal.nativeFs = 250;
        r.signal.channels = {QVector<float>(2500, 0.0f)};
        for (int s = 250; s < 2500; s += 250) r.signal.channels[0][s] = 1.5f;
        SignalAnalyzer analyzer;
        const auto result = analyzer.analyze(r);
        QVERIFY(!result.rrIntervals.isEmpty());
        for (int rr : result.rrIntervals) QCOMPARE(rr, 250);
        QVERIFY(std::abs(result.meanHr - 60.0) < 0.5);
    }

    void test_full_record_default_episode()
    {
        EcgRecord r;
        r.signal.nativeFs = 250;
        r.signal.channels = {QVector<float>(2500, 0.0f)};
        SignalAnalyzer analyzer;
        const auto result = analyzer.analyze(r);
        QCOMPARE(result.episodes.size(), 1);
        QCOMPARE(result.episodes.first().endSample, 2500);
    }

    void test_configurable_episode_window()
    {
        EcgRecord r;
        r.signal.nativeFs = 250;
        r.signal.channels = {QVector<float>(7500, 0.0f)};
        SignalAnalyzer analyzer;
        const auto result = analyzer.analyze(r, 10.0);
        QCOMPARE(result.episodes.size(), 3);
    }

    void test_lead_availability_mask()
    {
        EcgRecord r;
        r.signal.nativeFs = 250;
        r.signal.channels = {QVector<float>(100, 1.0f), QVector<float>(100, qSNaN())};
        SignalAnalyzer analyzer;
        const auto result = analyzer.analyze(r);
        QCOMPARE(result.leadAvailability.size(), 2);
        QVERIFY(result.leadAvailability[0]);
        QVERIFY(!result.leadAvailability[1]);
    }
};

QObject* createSignalTest() { return new SignalTest; }
#include "test_signal.moc"
