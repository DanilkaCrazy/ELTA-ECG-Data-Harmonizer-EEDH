#include <QtTest>
#include "gui/dashboards/dashboards.h"
#include "adapters/demo/demo_provider.h"

class FakeLabels : public ILabelStore {
public:
    QVector<ReferenceLabel> labels(const QUuid&) const override { return {ReferenceLabel{"AF", "WFDB", "AF", LabelStatus::Confirmed}}; }
    void save(const QUuid&, const QVector<ReferenceLabel>&) override {}
};
class FakeQc : public IQcStore {
public:
    QVector<QcReport> reports() const override { QcReport r; r.overallStatus = "WARNING"; return {r}; }
    void save(const QcReport&) override {}
};

class DashboardsTest : public QObject
{
    Q_OBJECT
private slots:
    void test_home_kpis_from_port()
    {
        DemoRecordRepository repo;
        HomeDashboard dash(&repo);
        QCOMPARE(dash.findChild<QLabel*>("kpiRecords")->text(), QString("12"));
    }

    void test_import_dashboard_filters()
    {
        ImportDashboard dash;
        ScanResult res;
        res.groups << ScanGroup{"100", "Сигнал + аннотации", "Найдено", {"100.hea"}, false}
                   << ScanGroup{"101", "Неизвестный формат", "Конфликт", {"101.x"}, false};
        dash.setResult(res);
        QCOMPARE(dash.visibleRows(), 2);
        dash.applyFilter(1);
        QCOMPARE(dash.visibleRows(), 1);
    }

    void test_no_blue_dots()
    {
        DemoRecordRepository repo;
        HomeDashboard dash(&repo);
        for (QObject* child : dash.findChildren<QObject*>())
            QVERIFY(!child->objectName().contains("dot", Qt::CaseInsensitive));
    }

    void test_labels_and_qc_dashboards()
    {
        FakeLabels labels;
        LabelsDashboard ld(&labels);
        QVERIFY(ld.findChildren<QWidget*>().size() > 1);
        FakeQc qc;
        QcDashboard qd(&qc);
        QVERIFY(qd.findChildren<QWidget*>().size() > 1);
    }
};

QObject* createDashboardsTest() { return new DashboardsTest; }
#include "test_dashboards.moc"
