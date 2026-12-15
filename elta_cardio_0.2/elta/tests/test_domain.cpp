#include <QtTest>
#include "domain/types.h"

class DomainTest : public QObject
{
    Q_OBJECT
private slots:
    void test_duration()
    {
        EcgRecord r;
        r.signal.nativeFs = 250.0;
        r.signal.channels = { QVector<float>(1000, 0.0f), QVector<float>(1000, 0.0f) };
        QCOMPARE(r.duration(), 4.0);
    }

    void test_calibrate()
    {
        QCOMPARE(calibrate(2048.0, 200.0, 1024.0), 5.12);
        QVERIFY(std::isnan(calibrate(100.0, 0.0, 0.0)));
        QVERIFY(std::isnan(calibrate(100.0, qSNaN(), 0.0)));
    }

    void test_channel_defaults()
    {
        Channel c;
        QVERIFY(std::isnan(c.gain));
        QVERIFY(c.available);
        QCOMPARE(c.adcZero, 0.0);
    }
};

QObject* createDomainTest() { return new DomainTest; }
#include "test_domain.moc"
