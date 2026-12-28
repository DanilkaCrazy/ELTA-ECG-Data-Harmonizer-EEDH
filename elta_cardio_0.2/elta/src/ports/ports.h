#pragma once
#include "domain/types.h"

// Метаданные записи без загрузки массива сигнала в память.
struct RecordSummary {
    QString sourceKey;        // ключ GUI: "dataset|record|variant"
    QString datasetName;
    QString datasetVersion;
    QString signalId;         // устойчивый UUID elta.ecg_signal
    QString sourceRecordId;   // устойчивый UUID elta.ecg_source_record
    QString sourceRecordKey;  // исходный идентификатор записи (ecg_id / record name)
    QString subjectKey;
    QString representation;   // "hr" / "lr" / пусто
    double nativeFs = 0.0;
    int channelCount = 0;
    qint64 sampleCount = 0;
    int annotationCount = 0;
    int recordLevelAnnotations = 0;
    int provenanceCount = 0;
    QString mappingStatus;
    QString storageUri;
    bool storageAvailable = true;
    QString sourceSha256;
    QString importFingerprint;
    QString adapterVersion;
    int splitFold = 0;
    QString splitPartition;
    QString splitName;
};

struct DatasetInfo {
    QString name;
    QString version;
    QString adapterVersion;
    int recordCount = 0;   // уникальные исходные записи (dataset, source_record_key)
    int signalCount = 0;   // сохранённые представления сигналов
    QString status = "READY";
};

struct ImportRequest {
    QString datasetRoot;
    QString datasetName;
    QString datasetVersion;
    QString variant = "hr";
    QStringList variants = {"hr"};  // PTB-XL: "hr", "lr" или оба
    QVector<int> ecgIds;
    QStringList wfdbRecords;
    qint64 start = 0;
    qint64 count = 5000;
};

struct ImportOutcome {
    int imported = 0;
    int skipped = 0;
    int failed = 0;
    bool cancelled = false;
    QStringList errors;
    QStringList importedKeys;
};

Q_DECLARE_METATYPE(ImportRequest)

class IImportService {
public:
    virtual ~IImportService() = default;
    virtual bool importBatch(const ImportRequest& request, ImportOutcome* out, QString* error) = 0;
};

class IRecordRepository {
public:
    virtual ~IRecordRepository() = default;
    virtual QVector<EcgRecord> records() const = 0;
    virtual QVector<RecordSummary> summaries() const
    {
        QVector<RecordSummary> out;
        for (const auto& r : records()) {
            RecordSummary s;
            s.sourceKey = r.sourceKey;
            s.datasetName = r.datasetId;
            s.sourceRecordKey = r.sourceKey;
            s.nativeFs = r.signal.nativeFs;
            s.channelCount = r.channels.size();
            s.sampleCount = r.signal.channels.isEmpty() ? 0 : r.signal.channels.first().size();
            out << s;
        }
        return out;
    }
    virtual QVector<DatasetInfo> datasets() const
    {
        QHash<QString, DatasetInfo> map;
        QSet<QString> uniqueRecords;
        for (const auto& s : summaries()) {
            auto& d = map[s.datasetName];
            if (d.name.isEmpty()) d.name = s.datasetName;
            d.version = s.datasetVersion;
            d.adapterVersion = s.adapterVersion;
            ++d.signalCount;
            const QString id = s.sourceRecordId.isEmpty() ? s.sourceRecordKey : s.sourceRecordId;
            uniqueRecords.insert(s.datasetName + "|" + s.datasetVersion + "|" + id);
        }
        for (const auto& key : uniqueRecords)
            map[key.section('|', 0, 0)].recordCount++;
        return map.values().toVector();
    }
    virtual bool loadSignal(const QString& key, EcgRecord* out, QString* error) const
    {
        for (const auto& r : records()) {
            if (r.sourceKey == key) { *out = r; return true; }
        }
        if (error) *error = "Запись не найдена: " + key;
        return false;
    }
    virtual bool removeByKey(const QString&) { return false; }
};

class IModelRegistry {
public:
    virtual ~IModelRegistry() = default;
    virtual bool add(const QString& manifestPath) = 0;
    virtual QVector<ModelSpec> models() const = 0;
};

class IModelRunner {
public:
    virtual ~IModelRunner() = default;
    virtual bool load(const ModelSpec& spec, QString* error) = 0;
    virtual Prediction run(const EcgRecord& record, const QVariantMap& config) = 0;
};

class IExperimentStore {
public:
    virtual ~IExperimentStore() = default;
    virtual bool save(const Experiment& experiment, const QVector<Prediction>& predictions) = 0;
    virtual QPair<Experiment, QVector<Prediction>> load(const QUuid& id) = 0;
};

class ILabelStore {
public:
    virtual ~ILabelStore() = default;
    virtual QVector<ReferenceLabel> labels(const QUuid& recordId) const = 0;
    virtual void save(const QUuid& recordId, const QVector<ReferenceLabel>& labels) = 0;
};

class IQcStore {
public:
    virtual ~IQcStore() = default;
    virtual QVector<QcReport> reports() const = 0;
    virtual void save(const QcReport& report) = 0;
};
