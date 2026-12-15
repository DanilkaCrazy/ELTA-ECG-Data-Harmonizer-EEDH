#include "analysis/labels/label_engine.h"

QVector<ReferenceLabel> LabelEngine::importAnnotations(const QVector<WfdbAnnotation>& annotations)
{
    QVector<ReferenceLabel> out;
    for (const auto& a : annotations) {
        ReferenceLabel label;
        label.sourceCode = a.type;
        label.sourceSystem = "WFDB";
        label.canonicalConcept = canonicalConcept(a.type);
        label.status = label.canonicalConcept.isEmpty() ? LabelStatus::Unmapped : LabelStatus::ReviewRequired;
        out << label;
    }
    if (out.isEmpty()) {
        ReferenceLabel unknown;
        unknown.sourceSystem = "WFDB";
        unknown.status = LabelStatus::Unknown;
        out << unknown;
    }
    return out;
}

bool LabelEngine::setStatus(ReferenceLabel& label, LabelStatus status, const QString& author, const QString& rationale)
{
    if (label.status == LabelStatus::Confirmed && status != LabelStatus::Confirmed) return false;
    label.status = status;
    m_history << LabelAuditEntry{label.sourceCode, status, author, rationale,
                                 QDateTime::currentDateTimeUtc().toString(Qt::ISODate)};
    return true;
}

QString LabelEngine::canonicalConcept(const QString& sourceCode) const
{
    if (sourceCode == "V") return "PVC";
    if (sourceCode == "AFIB") return "AF";
    if (sourceCode == "N") return "NORMAL";
    return {};
}
