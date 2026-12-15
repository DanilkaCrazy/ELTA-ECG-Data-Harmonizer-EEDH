#pragma once
#include "domain/types.h"

inline const QString kUnavailable = QStringLiteral("UNAVAILABLE");

enum class QcProfile { RhythmAnalysis, BeatClassification, MorphologyAnalysis, TwelveLeadAnalysis, GeneralMlTraining };

class QcEngine
{
public:
    QcReport evaluate(const EcgRecord& record, QcProfile profile);
    bool fitFor(const QcReport& report, QcProfile profile) const;
};

QString qtMeasurement(const QVector<float>* tWaveEnd, double* value);
