#pragma once
#include "domain/types.h"
#include "adapters/wfdb/annotation_reader.h"

struct LabelAuditEntry {
    QString sourceCode;
    LabelStatus status;
    QString author;
    QString rationale;
    QString timestamp;
};

class LabelEngine
{
public:
    QVector<ReferenceLabel> importAnnotations(const QVector<WfdbAnnotation>& annotations);
    bool setStatus(ReferenceLabel& label, LabelStatus status, const QString& author, const QString& rationale);
    QString canonicalConcept(const QString& sourceCode) const;
    QVector<LabelAuditEntry> history() const { return m_history; }
private:
    QVector<LabelAuditEntry> m_history;
};
