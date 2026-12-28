#pragma once
#include "domain/types.h"

struct RealQcProfile {
    QString name = "RHYTHM_ANALYSIS";
    double minFs = 100.0;
    double maxFs = 2000.0;
    int expectedLeads = 12;     // 0 = без проверки числа отведений
    double minDurationS = 2.0;
    double minStdDevMv = 0.005;
    double maxAbsMv = 5.0;
    double maxGapS = 0.5;
    double maxNonFiniteRatio = 0.0;
};

// Проверки качества реального сигнала; исходный сигнал не изменяется.
QcReport analyzeRealSignalQc(const EcgRecord& record, const RealQcProfile& profile = RealQcProfile{});
