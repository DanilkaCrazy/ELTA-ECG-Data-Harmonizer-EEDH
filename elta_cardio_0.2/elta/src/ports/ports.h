#pragma once
#include "domain/types.h"

class IRecordRepository {
public:
    virtual ~IRecordRepository() = default;
    virtual QVector<EcgRecord> records() const = 0;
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
