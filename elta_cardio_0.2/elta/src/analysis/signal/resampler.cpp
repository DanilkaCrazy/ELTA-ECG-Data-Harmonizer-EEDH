#include "analysis/signal/resampler.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr double PI = 3.14159265358979323846;

// Windowed-sinc low-pass FIR с отражением границ: подавляет частоты выше
// нового Найквиста перед интерполяцией при понижении частоты дискретизации.
QVector<float> firLowpass(const QVector<float>& x, double fromFs, double cutoffHz)
{
    const double wc = PI * cutoffHz / fromFs;
    const int half = std::max(16, int(std::ceil(4.0 * fromFs / std::max(1.0, cutoffHz))));
    const int taps = 2 * half + 1;
    QVector<double> h(taps);
    double sum = 0.0;
    for (int i = -half; i <= half; ++i) {
        const double w = 0.5 * (1.0 + std::cos(PI * i / half)); // окно Ханна
        const double sinc = (i == 0) ? (wc / PI)
                                     : (std::sin(wc * i) / (PI * i));
        h[i + half] = sinc * w;
        sum += h[i + half];
    }
    if (std::abs(sum) > 1e-12)
        for (double& v : h) v /= sum;

    QVector<float> y(x.size());
    for (qsizetype n = 0; n < x.size(); ++n) {
        double acc = 0.0;
        for (int i = -half; i <= half; ++i) {
            qsizetype idx = n + i;
            if (idx < 0) idx = -idx;
            if (idx >= x.size()) idx = 2 * x.size() - 2 - idx;
            idx = std::clamp(idx, qsizetype(0), qsizetype(x.size() - 1));
            acc += double(x[idx]) * h[i + half];
        }
        y[n] = float(acc);
    }
    return y;
}
}

QVector<float> resampleSignal(const QVector<float>& input, double fromFs, double toFs, bool antiAlias)
{
    QVector<float> out;
    if (input.isEmpty() || fromFs <= 0.0 || toFs <= 0.0) return out;
    const double ratio = toFs / fromFs;
    const qsizetype n = qsizetype(std::ceil(input.size() * ratio));
    out.resize(n);

    const QVector<float> src = (antiAlias && ratio < 1.0)
                                   ? firLowpass(input, fromFs, 0.46 * toFs)
                                   : input;
    for (qsizetype k = 0; k < n; ++k) {
        const double srcPos = double(k) / ratio;
        const qsizetype base = qsizetype(srcPos);
        const qsizetype i0 = std::clamp(base, qsizetype(0), qsizetype(src.size() - 1));
        const qsizetype i1 = std::clamp(base + 1, qsizetype(0), qsizetype(src.size() - 1));
        const double frac = std::clamp(srcPos - base, 0.0, 1.0);
        out[k] = float(double(src[i0]) * (1.0 - frac) + double(src[i1]) * frac);
    }
    return out;
}
