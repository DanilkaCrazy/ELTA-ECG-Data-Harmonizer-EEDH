#pragma once
#include "domain/types.h"
#include "adapters/scan/scanner.h"
#include "analysis/labels/label_engine.h"
#include <QSharedPointer>

struct AppState {
    ScanResult lastScan;
    QString rootPath;
    QStringList importedKeys;
    QStringList recentTasks;
    QVector<ReferenceLabel> labels;
    QVector<LabelAuditEntry> labelHistory;
    QHash<QString, EcgRecord> derivedSignals;
    QHash<QString, double> processingLog;
    QHash<QString, QString> mappingRules;
    QString status = "Готово";
};
