#include <QtTest>
#include <cmath>
#include "analysis/signal/resampler.h"

namespace { constexpr double PI = 3.14159265358979323846; }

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

    void test_anti_alias_suppresses_above_new_nyquist()
    {
        auto rms = [](const QVector<float>& v) {
            double s = 0.0;
            const int begin = v.size() / 4, end = 3 * v.size() / 4;
            for (int i = begin; i < end; ++i) s += double(v[i]) * v[i];
            return std::sqrt(s / std::max(1, end - begin));
        };
        // 180 Гц при 500 Гц → новый Найквист 125 Гц (250 Гц): без фильтра
        // возникает алиасинг на 70 Гц, с фильтром тон подавляется.
        QVector<float> high(5000);
        for (int i = 0; i < high.size(); ++i)
            high[i] = float(std::sin(2.0 * PI * 180.0 * i / 500.0));
        const auto filtered = resampleSignal(high, 500.0, 250.0, true);
        const auto raw = resampleSignal(high, 500.0, 250.0, false);
        QCOMPARE(filtered.size(), 2500);
        QVERIFY(rms(filtered) < 0.08 * rms(raw));

        // Полоса пропускания сохраняется.
        QVector<float> pass(5000);
        for (int i = 0; i < pass.size(); ++i)
            pass[i] = float(std::sin(2.0 * PI * 10.0 * i / 500.0));
        const auto outPass = resampleSignal(pass, 500.0, 250.0, true);
        QVERIFY(rms(outPass) > 0.85 * rms(pass));
    }
};

QObject* createResamplerTest() { return new ResamplerTest; }
#include "test_resampler.moc"
