#pragma once
#include "ports/ports.h"
#include <QDir>

class JsonExperimentStore : public IExperimentStore
{
public:
    explicit JsonExperimentStore(QString root = QDir::currentPath() + "/experiments");
    bool save(const Experiment& experiment, const QVector<Prediction>& predictions) override;
    QPair<Experiment, QVector<Prediction>> load(const QUuid& id) override;
private:
    QString m_root;
    QString pathFor(const QUuid& id) const;
};

class JsonModelRegistry : public IModelRegistry
{
public:
    explicit JsonModelRegistry(QString root = QDir::currentPath() + "/models");
    bool add(const QString& manifestPath) override;
    QVector<ModelSpec> models() const override;
private:
    QString m_root;
    QString filePath() const;
};
