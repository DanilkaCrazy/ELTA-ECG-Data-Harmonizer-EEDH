#include <QtTest>
#include <cmath>
#include "analysis/signal/resampler.h"

class ResamplerTest : public QObject
{
    Q_OBJECT
private slots:
    void test_downsample_length()
    {
        QVector<float> input(5000, 1.0f);
        const auto out = resampleSignal(input, 500.0, 250.0, true);
        QCOMPARE(out.size(), 2500);
        for (float v : out) QVERIFY(std::isfinite(v));
        QCOMPARE(input.size(), 5000);
    }

    void test_upsample_length()
    {
        QVector<float> input(100, 1.0f);
        const auto out = resampleSignal(input, 100.0, 200.0, false);
        QCOMPARE(out.size(), 200);
    }

    void test_invalid_rates()
    {
        QVERIFY(resampleSignal({1, 2, 3}, 0.0, 250.0).isEmpty());
    }
};

QObject* createResamplerTest() { return new ResamplerTest; }
#include "test_resampler.moc"
