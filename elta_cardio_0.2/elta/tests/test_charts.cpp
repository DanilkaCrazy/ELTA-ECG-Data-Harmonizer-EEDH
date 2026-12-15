#include <QtTest>
#include "gui/common/charts.h"

class ChartsTest : public QObject
{
    Q_OBJECT
private slots:
    void test_line_chart_mapping()
    {
        LineChart chart;
        chart.setSeries({0, 1, 2, 3}, "HR");
        QCOMPARE(chart.series().size(), 4);
        QCOMPARE(chart.title(), QString("HR"));
        QVERIFY(std::isnan(chart.threshold()));
        chart.setThreshold(60.0);
        QCOMPARE(chart.threshold(), 60.0);
    }

    void test_bar_chart_labels()
    {
        BarChart chart;
        QCOMPARE(chart.labels().size(), 0);
        chart.setValues({1.0, 2.0}, {"A", "B"});
        QCOMPARE(chart.values().size(), 2);
        QCOMPARE(chart.labels().size(), 2);
        QCOMPARE(chart.labels().at(1), QString("B"));
    }

    void test_histogram_bins()
    {
        Histogram h;
        h.setValues(QVector<double>(100, 1.0), 10);
        QCOMPARE(h.binCount(), 10);
        h.setValues({}, -3);
        QCOMPARE(h.binCount(), 1);
    }
};

QObject* createChartsTest() { return new ChartsTest; }
#include "test_charts.moc"
