#include "analysis/qc/real_qc_engine.h"
#include <algorithm>
#include <cmath>

QcReport analyzeRealSignalQc(const EcgRecord& record, const RealQcProfile& profile)
{
    QcReport report;
    report.recordId = record.id;
    const double fs = record.signal.nativeFs;
    const qint64 total = record.totalSamples > 0
                             ? record.totalSamples
                             : (record.signal.channels.isEmpty() ? 0 : record.signal.channels.first().size());
    const double duration = fs > 0.0 ? double(total) / fs : 0.0;

    auto add = [&](const QString& rule, const QString& status, const QString& value) {
        report.results << QcResult{rule, status, value};
    };

    const bool fsOk = std::isfinite(fs) && fs >= profile.minFs && fs <= profile.maxFs;
    add("SAMPLING_RATE", fsOk ? "PASS" : "ERROR", QString::number(fs, 'f', 1) + " Гц");

    const int leads = record.channels.size();
    const bool leadsOk = profile.expectedLeads == 0 || leads == profile.expectedLeads;
    add("LEAD_COUNT", leadsOk ? "PASS" : "WARNING", QString::number(leads));

    const bool durOk = duration >= profile.minDurationS;
    add("DURATION", durOk ? "PASS" : "WARNING", QString::number(duration, 'f', 1) + " с");

    if (record.signal.channels.isEmpty()) {
        add("NON_FINITE", "ERROR", "нет отсчётов");
        add("FLATLINE", "ERROR", "нет отсчётов");
        add("SATURATION", "ERROR", "нет отсчётов");
        add("GAPS", "ERROR", "нет отсчётов");
        report.overallStatus = "ERROR";
        return report;
    }

    qsizetype nonFinite = 0, totalSamples = 0, saturated = 0;
    qint64 maxZeroRun = 0;
    int flatChannels = 0;
    double minChannelStd = 1e9;
    const qint64 gapSamples = qint64(profile.maxGapS * std::max(1.0, fs));
    for (const auto& ch : record.signal.channels) {
        double sum = 0.0, sumSq = 0.0;
        qint64 zeroRun = 0;
        for (float v : ch) {
            ++totalSamples;
            if (!std::isfinite(v)) { ++nonFinite; zeroRun = 0; continue; }
            sum += v;
            sumSq += double(v) * v;
            if (std::abs(v) >= profile.maxAbsMv) ++saturated;
            if (std::abs(v) < 1e-6) {
                ++zeroRun;
                maxZeroRun = std::max(maxZeroRun, zeroRun);
            } else zeroRun = 0;
        }
        const double mean = ch.isEmpty() ? 0.0 : sum / ch.size();
        const double var = ch.isEmpty() ? 0.0 : std::max(0.0, sumSq / ch.size() - mean * mean);
        const double sd = std::sqrt(var);
        minChannelStd = std::min(minChannelStd, sd);
        if (sd < profile.minStdDevMv) ++flatChannels;
    }
    const double nonFiniteRatio = totalSamples > 0 ? double(nonFinite) / totalSamples : 1.0;
    add("NON_FINITE", nonFiniteRatio <= profile.maxNonFiniteRatio ? "PASS" : "ERROR",
        QString::number(nonFiniteRatio, 'f', 5));
    add("FLATLINE", flatChannels == 0 ? "PASS" : "WARNING", QString::number(flatChannels));
    add("SATURATION", saturated == 0 ? "PASS" : "WARNING", QString::number(saturated));
    add("GAPS", gapSamples > 0 && maxZeroRun >= gapSamples ? "WARNING" : "PASS",
        QString::number(maxZeroRun) + " отсчётов");
    add("MIN_CHANNEL_STD", minChannelStd >= profile.minStdDevMv ? "PASS" : "WARNING",
        QString::number(minChannelStd, 'f', 5) + " мВ");

    bool hasError = false, hasWarning = false;
    for (const auto& r : report.results) {
        hasError |= r.status == "ERROR";
        hasWarning |= r.status == "WARNING";
    }
    report.overallStatus = hasError ? "ERROR" : (hasWarning ? "WARNING" : "PASS");
    return report;
}
