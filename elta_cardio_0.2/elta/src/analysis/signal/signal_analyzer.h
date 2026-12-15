#pragma once
#include "domain/types.h"
#include "analysis/qc/qc_engine.h"

struct RPeak {
    int sample = 0;
    double amplitude = 0.0;
    int channelIndex = 0;
};

struct Episode {
    int startSample = 0;
    int endSample = 0;
    QString metrics;
};

struct SignalAnalysis {
    QVector<RPeak> rPeaks;
    QVector<int> rrIntervals;
    QVector<double> instantaneousHr;
    double meanHr = 0.0;
    QVector<QcResult> quality;
    QVector<Episode> episodes;
    QVector<bool> leadAvailability;
};

class SignalAnalyzer
{
public:
    SignalAnalysis analyze(const EcgRecord& record, double episodeWindowSeconds = 0.0);
};
