#include <QtTest>
#include <QTemporaryDir>
#include "gui/workstation/workstation.h"

class WorkstationTest : public QObject
{
    Q_OBJECT
private slots:
    void test_attention_bands_visible()
    {
        EcgRecord r;
        r.sourceKey = "ECG00001";
        r.signal.nativeFs = 500;
        r.signal.channels = {QVector<float>(5000, 0.1f)};
        r.channels.resize(1);
        Workstation w;
        QVERIFY(w.openRecord(r));
        w.view->setStart(0);
        w.view->setSpan(5);
        QCOMPARE(w.view->visibleAttentionCount(), 0);
        w.setAttentionFor("ECG00001", {AttentionRegion{"II", "", 1000, 1500, 0.8, "AF"}});
        QCOMPARE(w.view->visibleAttentionCount(), 1);
    }

    void test_independent_track_scales()
    {
        Workstation w;
        EcgRecord a, b;
        a.sourceKey = "A"; a.signal.nativeFs = 250; a.signal.channels = {QVector<float>(2500, 1.0f)};
        b.sourceKey = "B"; b.signal.nativeFs = 500; b.signal.channels = {QVector<float>(5000, 1.0f)};
        QVERIFY(w.openRecord(a));
        QVERIFY(w.openRecord(b));
        w.view->verticalScales[0] = 2.0;
        QCOMPARE(w.view->horizontalSpan(), w.view->span);
        QCOMPARE(w.view->verticalScale(0), 2.0);
        QCOMPARE(w.view->verticalScale(1), 1.0);
    }

    void test_session_roundtrip()
    {
        QTemporaryDir dir;
        Workstation w;
        EcgRecord r;
        r.sourceKey = "S1"; r.signal.nativeFs = 500; r.signal.channels = {QVector<float>(5000, 1.0f)};
        EcgRecord r2; r2.sourceKey = "S2"; r2.signal.nativeFs = 250; r2.signal.channels = {QVector<float>(2500, 1.0f)};
        QVERIFY(w.openRecord(r));
        QVERIFY(w.openRecord(r2));
        w.view->setSpan(9.0);
        w.saveSession(dir.path() + "/session.json");
        class Repo : public IRecordRepository {
        public:
            QVector<EcgRecord> records() const override {
                EcgRecord a; a.sourceKey = "S1"; a.signal.nativeFs = 500; a.signal.channels = {QVector<float>(5000, 1.0f)};
                EcgRecord b; b.sourceKey = "S2"; b.signal.nativeFs = 250; b.signal.channels = {QVector<float>(2500, 1.0f)};
                return {a, b};
            }
        } repo;
        Workstation loaded;
        loaded.setRepository(&repo);
        QVERIFY(loaded.loadSession(dir.path() + "/session.json"));
        QCOMPARE(loaded.view->horizontalSpan(), 9.0);
        QCOMPARE(loaded.trackCount(), 2);
    }
};

QObject* createWorkstationTest() { return new WorkstationTest; }
#include "test_workstation.moc"
