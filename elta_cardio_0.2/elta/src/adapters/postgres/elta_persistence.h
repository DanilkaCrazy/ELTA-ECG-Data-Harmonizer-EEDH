#pragma once
#include "core/domain/ecg_ir.h"

struct PersistenceOptions {
    QString datasetName = "MIT-BIH Arrhythmia";
    QString datasetVersion = "1.0.0";
    QString subjectKey;
    QString cdmProfile = "5.5";
};

struct PersistenceCounts {
    int signalCount = 0;
    int channels = 0;
    int annotations = 0;
    int provenanceCount = 0;
    QString storageUri;
    int recordLevelAnnotations = 0;
    int splitRows = 0;
    QString subjectKey;
    QString splitName;
    QString splitSubjectKey;
    int splitFold = 0;
    QString splitPartition;
};

class EltaPersistence
{
public:
    explicit EltaPersistence(QString scriptPath = QStringLiteral(ELTA_PERSISTENCE_SCRIPT));
    bool importRecord(const EcgIrRecord& record, const PersistenceOptions& options,
                      const QString& storageUri, QString* error,
                      const QString& operationId = QString()) const;
    bool clean(const QString& datasetName, QString* error) const;
    bool verify(const QString& datasetName, const QString& sourceRecordKey,
                const QByteArray& fingerprint, PersistenceCounts* out, QString* error) const;
private:
    QString m_script;
};
