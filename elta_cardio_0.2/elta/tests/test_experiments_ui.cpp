#include <QtTest>
#include "gui/experiments/comparison_view.h"
#include "gui/analysis/analysis_view.h"

class ExperimentsUiTest : public QObject
{
    Q_OBJECT
private slots:
    void test_comparison_separates_modes()
    {
        ComparisonView view;
        view.setResults({MetricsResult{"Accuracy", 0.94, "reference"},
                         MetricsResult{"MacroF1", 0.78, "reference"},
                         MetricsResult{"VT Recall", 0.61, "reference"}},
                        {AgreementResult{"M0-M1", 90.0, "FullAgreementPercent"},
                         AgreementResult{"M0-M1", 0.8, "CohenKappa"}});
        QCOMPARE(view.metricRowCount(), 3);
        QCOMPARE(view.agreementRowCount(), 2);
    }

    void test_analysis_view_sections()
    {
        AnalysisView view;
        QCOMPARE(view.sectionCount(), 8);
        EcgRecord r;
        r.signal.nativeFs = 250;
        r.signal.channels = {QVector<float>(2500, 1.0f)};
        SignalAnalysis analysis;
        analysis.leadAvailability = {true};
        analysis.rPeaks << RPeak{100, 1.0, 0};
        analysis.meanHr = 60.0;
        analysis.episodes << Episode{0, 2500, "v1"};
        view.setAnalysis(analysis);
        for (QObject* child : view.findChildren<QLabel*>())
            if (child->objectName().startsWith("sectionBody")) QVERIFY(!child->property("text").toString().isEmpty());
    }

    void test_episode_window_default()
    {
        EcgRecord r;
        r.signal.nativeFs = 250;
        r.signal.channels = {QVector<float>(2500, 1.0f)};
        SignalAnalyzer analyzer;
        const auto analysis = analyzer.analyze(r);
        QCOMPARE(analysis.episodes.size(), 1);
        QCOMPARE(analysis.episodes.first().endSample, 2500);
    }
};

QObject* createExperimentsUiTest() { return new ExperimentsUiTest; }
#include "test_experiments_ui.moc"
