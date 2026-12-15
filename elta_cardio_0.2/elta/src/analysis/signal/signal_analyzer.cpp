#include "analysis/signal/signal_analyzer.h"
#include <cmath>
#include <algorithm>

SignalAnalysis SignalAnalyzer::analyze(const EcgRecord& record, double episodeWindowSeconds)
{
    SignalAnalysis out;
    const double fs = record.signal.nativeFs;
    if (fs <= 0.0 || record.signal.channels.isEmpty()) return out;

    const int samples = record.signal.channels.first().size();
    const int refractory = std::max(1, static_cast<int>(0.2 * fs));
    static const QString kMethod = QStringLiteral("elta_qrs_adaptive_v1");

    for (int ch = 0; ch < record.signal.channels.size(); ++ch) {
        const QVector<float>& data = record.signal.channels[ch];
        out.leadAvailability << (!data.isEmpty() && std::any_of(data.cbegin(), data.cend(), [](float v) { return std::isfinite(v); }));
        double sum = 0.0, max = -1e30;
        int finite = 0;
        for (float v : data) {
            if (!std::isfinite(v)) continue;
            sum += v; max = std::max(max, static_cast<double>(v)); ++finite;
        }
        if (finite == 0) continue;
        const double mean = sum / finite;
        const double threshold = mean + 0.5 * std::max(1e-6, max - mean);
        int last = -refractory;
        for (int i = 1; i + 1 < data.size(); ++i) {
            if (!std::isfinite(data[i]) || !std::isfinite(data[i - 1]) || !std::isfinite(data[i + 1])) continue;
            if (data[i] < threshold || data[i] <= data[i - 1] || data[i] < data[i + 1]) continue;
            if (i - last < refractory) continue;
            out.rPeaks << RPeak{i, static_cast<double>(data[i]), ch};
            last = i;
        }
    }

    std::sort(out.rPeaks.begin(), out.rPeaks.end(), [](const RPeak& a, const RPeak& b) {
        return a.sample < b.sample;
    });
    // Use the first available channel for RR and HR, matching the workstation's default lead.
    QVector<int> primary;
    for (const auto& p : out.rPeaks) if (p.channelIndex == 0) primary << p.sample;
    for (int i = 1; i < primary.size(); ++i) {
        const int rr = primary[i] - primary[i - 1];
        out.rrIntervals << rr;
        out.instantaneousHr << (rr > 0 ? 60.0 * fs / rr : 0.0);
    }
    double hrSum = 0.0;
    for (double h : out.instantaneousHr) hrSum += h;
    out.meanHr = out.instantaneousHr.isEmpty() ? 0.0 : hrSum / out.instantaneousHr.size();

    const int window = episodeWindowSeconds > 0.0 ? std::max(1, static_cast<int>(episodeWindowSeconds * fs)) : samples;
    for (int start = 0; start < samples; start += window) {
        const int end = std::min(samples, start + window);
        Episode e;
        e.startSample = start;
        e.endSample = end;
        e.metrics = QString("%1; R-пиков: %2").arg(kMethod).arg(
            std::count_if(out.rPeaks.cbegin(), out.rPeaks.cend(), [start, end](const RPeak& p) {
                return p.sample >= start && p.sample < end;
            }));
        out.episodes << e;
    }

    QcEngine qc;
    out.quality = qc.evaluate(record, QcProfile::RhythmAnalysis).results;
    return out;
}
