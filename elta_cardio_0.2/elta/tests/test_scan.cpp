#include <QtTest>
#include <QTemporaryDir>
#include "adapters/scan/scanner.h"
#include "adapters/wfdb/annotation_reader.h"

class ScanTest : public QObject
{
    Q_OBJECT
private slots:
    void test_incomplete_wfdb_group()
    {
        QTemporaryDir dir;
        QFile h(dir.path() + "/100.hea");
        QVERIFY(h.open(QIODevice::WriteOnly));
        h.write("100 1 250 1000\n100.dat 16 200 0 0 0 II\n");
        h.close();
        const ScanResult res = scanDirectory(dir.path());
        QCOMPARE(res.groups.size(), 1);
        QCOMPARE(res.groups.first().state, QString("Неполная"));
    }

    void test_duplicate_marked_not_merged()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/a");
        QDir().mkpath(dir.path() + "/b");
        for (const QString& p : {QString("/a/x.csv"), QString("/b/x.csv")}) {
            QFile f(dir.path() + p);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("time,lead\n0,1\n");
        }
        const ScanResult res = scanDirectory(dir.path());
        QCOMPARE(res.groups.size(), 2);
        QVERIFY(res.groups[0].duplicate);
        QVERIFY(res.groups[1].duplicate);
    }

    void test_annotation_categories()
    {
        QTemporaryDir dir;
        const QString path = dir.path() + "/100.atr";
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray::fromHex("01640e64"));
        f.close();
        QString error;
        const QVector<WfdbAnnotation> a = readWfdbAnnotations(path, &error);
        QCOMPARE(a.size(), 2);
        QCOMPARE(a[0].type, QString("N"));
        QCOMPARE(a[0].category, AnnotationCategory::Beat);
        QCOMPARE(a[1].type, QString("AFIB"));
        QCOMPARE(a[1].category, AnnotationCategory::Rhythm);
        QVERIFY(error.isEmpty());
    }
};

QObject* createScanTest() { return new ScanTest; }
#include "test_scan.moc"
