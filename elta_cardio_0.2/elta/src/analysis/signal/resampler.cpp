#include "analysis/signal/resampler.h"
#include <cmath>
#include <algorithm>

QVector<float> resampleSignal(const QVector<float>& input, double fromFs, double toFs, bool antiAlias)
{
    QVector<float> out;
    if (input.isEmpty() || fromFs <= 0.0 || toFs <= 0.0) return out;
    const double ratio = toFs / fromFs;
    const qsizetype n = qsizetype(std::ceil(input.size() * ratio));
    out.resize(n);
    const int window = antiAlias && ratio < 1.0 ? std::max(1, int(1.0 / ratio)) : 1;
    for (qsizetype k = 0; k < n; ++k) {
        const double srcPos = double(k) / ratio;
        const qsizetype base = qsizetype(srcPos);
        double sum = 0.0;
        int count = 0;
        for (int d = -window; d <= window; ++d) {
            const qsizetype idx = base + d;
            if (idx < 0 || idx >= input.size()) continue;
            sum += input[idx];
            ++count;
        }
        const double filtered = count > 0 ? sum / count : 0.0;
        const qsizetype i0 = std::clamp(base, qsizetype(0), qsizetype(input.size() - 1));
        const qsizetype i1 = std::clamp(base + 1, qsizetype(0), qsizetype(input.size() - 1));
        const double frac = srcPos - base;
        const double interpolated = filtered * (1.0 - frac) + double(input[i1]) * frac;
        out[k] = float(interpolated);
    }
    return out;
}
