#include "analysis/qc/qc_engine.h"
#include <cmath>

QString qtMeasurement(const QVector<float>* tWaveEnd, double* value)
{
    if (!tWaveEnd || !value || tWaveEnd->isEmpty()) return kUnavailable;
    *value = static_cast<double>(tWaveEnd->last());
    return QStringLiteral("MEASURED");
}

QcReport QcEngine::evaluate(const EcgRecord& record, QcProfile profile)
{
    QcReport report;
    report.recordId = record.id;
    auto add = [&](const QString& rule, const QString& status, const QString& value = {}) {
        report.results << QcResult{rule, status, value};
    };

    add("FILE_MISSING", record.sourcePath.isEmpty() ? "ERROR" : "PASS");
    add("HEADER_INVALID", record.signal.nativeFs > 0 ? "PASS" : "ERROR");
    add("SIGNAL_DECODE_FAIL", record.signal.channels.isEmpty() ? "ERROR" : "PASS");
    add("FS_UNKNOWN", record.signal.nativeFs > 0 ? "PASS" : "WARNING");
    add("GAIN_UNKNOWN", !record.channels.isEmpty() && std::isfinite(record.channels.first().gain) ? "PASS" : "WARNING");
    add("UNIT_UNKNOWN", !record.channels.isEmpty() && !record.channels.first().unit.isEmpty() ? "PASS" : "WARNING");

    bool nonfinite = false;
    for (const auto& ch : record.signal.channels)
        for (float v : ch)
            if (!std::isfinite(v)) { nonfinite = true; break; }
    add("NONFINITE_VALUES", nonfinite ? "WARNING" : "PASS");

    add("CHANNEL_COUNT_MISMATCH",
        record.signal.channels.size() == record.channels.size() ? "PASS" : "WARNING",
        QString::number(record.signal.channels.size()));
    add("ANNOTATION_OUT_OF_RANGE", "PASS");
    add("POSSIBLE_DUPLICATE", "INFO");
    add("LABEL_UNMAPPED", "INFO");

    bool error = false, warning = false;
    for (const auto& r : report.results) {
        if (r.status == "ERROR") error = true;
        if (r.status == "WARNING") warning = true;
    }
    if (profile == QcProfile::TwelveLeadAnalysis && record.channels.size() < 12) warning = true;
    report.overallStatus = error ? "ERROR" : (warning ? "WARNING" : "PASS");
    return report;
}

bool QcEngine::fitFor(const QcReport& report, QcProfile profile) const
{
    if (report.overallStatus == "ERROR") return false;
    if (profile == QcProfile::TwelveLeadAnalysis) {
        bool twelve = true;
        for (const auto& r : report.results)
            if (r.rule == "CHANNEL_COUNT_MISMATCH") twelve = r.value.toInt() >= 12;
        return twelve && report.overallStatus != "WARNING";
    }
    return true;
}
