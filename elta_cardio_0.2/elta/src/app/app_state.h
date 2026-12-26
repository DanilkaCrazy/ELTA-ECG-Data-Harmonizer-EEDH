#pragma once
#include "domain/types.h"
#include "adapters/scan/scanner.h"
#include "analysis/labels/label_engine.h"
#include <QSharedPointer>

struct ProjectInfo {
    QString name;
    QString description;
    int records = 0;
    bool active = false;
};

struct Profile {
    QUuid id = QUuid::createUuid();
    QString name;
    double targetFs = 250.0;
    QStringList leads;
    QString qcProfile = "RHYTHM_ANALYSIS";
    double episodeWindow = 10.0;
};

enum class WorkspaceMode { Demo, Integrated };
enum class WorkspaceStatus { Connected, Disconnected, Empty, Error };

struct AppState {
    WorkspaceMode mode = WorkspaceMode::Demo;
    WorkspaceStatus backendStatus = WorkspaceStatus::Disconnected;
    QString backendError;
    int missingHdf5Files = 0;
    ScanResult lastScan;
    QVector<ProjectInfo> projects;
    QVector<Profile> profiles;
    Profile activeProfile;
    int language = 0; // 0 = RU, 1 = EN
    bool darkTheme = false;
    QString rootPath;
    QStringList importedKeys;
    QStringList deletedKeys;
    QStringList recentTasks;
    QVector<ReferenceLabel> labels;
    QVector<LabelAuditEntry> labelHistory;
    QHash<QString, EcgRecord> derivedSignals;
    QHash<QString, double> processingLog;
    QHash<QString, QString> mappingRules;
    QString status = "Готово";
};
