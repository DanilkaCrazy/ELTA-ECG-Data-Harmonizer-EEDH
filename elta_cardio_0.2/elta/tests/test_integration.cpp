#include <QtTest>
#include <QRegularExpression>
#include "app/main_window.h"

class IntegrationTest : public QObject
{
    Q_OBJECT
private slots:
    void test_all_sections_construct()
    {
        MainWindow window;
        QCOMPARE(window.navCount(), 10);
        QCOMPARE(QStringList(MainWindow::items()).size(), 10);
        for (int i = 0; i < window.navCount(); ++i)
            QVERIFY(window.pageAt(i) != nullptr);
    }

    void test_no_decorative_markers()
    {
        MainWindow window;
        for (QObject* child : window.findChildren<QObject*>())
            QVERIFY(!QRegularExpression("(?i)dot|marker|decor").match(child->objectName()).hasMatch());
    }

    void test_scan_and_comparison_flow()
    {
        MainWindow window;
        ScanResult res;
        res.groups << ScanGroup{"100", "Сигнал + аннотации", "Найдено", {"100.hea"}, false};
        window.setScanResult(res);
        window.setComparison({MetricsResult{"Accuracy", 0.9, "reference"}},
                             {AgreementResult{"M0-M1", 0.85, "CohenKappa"}});
        QVERIFY(window.pageAt(2) != nullptr);
        QVERIFY(window.pageAt(6) != nullptr);
    }
};

QObject* createIntegrationTest() { return new IntegrationTest; }
#include "test_integration.moc"
