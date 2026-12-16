#pragma once
#include "domain/types.h"

struct EvaluationInput {
    QVector<Prediction> predictions;
    QVector<ReferenceLabel> references;
    QVector<QUuid> recordIds;
    QVariantMap splitPolicy;
};

class EvaluationEngine
{
public:
    QVector<MetricsResult> evaluateAgainstReference(const EvaluationInput& input);
    QVector<AgreementResult> evaluateAgreement(const QVector<QVector<QString>>& perModelLabels);
    QVector<QUuid> patientAwareSplit(const QVector<QUuid>& ids, const QStringList& patientIds);
    QVector<QUuid> leaveOneSourceOut(const QVector<QUuid>& ids, const QStringList& sourceIds);
    QHash<QString, QHash<QString, int>> confusionMatrix() const { return m_confusion; }
private:
    QHash<QString, QHash<QString, int>> m_confusion;
};
