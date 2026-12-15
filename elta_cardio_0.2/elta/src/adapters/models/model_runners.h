#pragma once
#include "ports/ports.h"

class DemoModelRunner : public IModelRunner
{
public:
    bool load(const ModelSpec& spec, QString* error) override;
    Prediction run(const EcgRecord& record, const QVariantMap& config) override;
};

class TorchScriptPythonRunner : public IModelRunner
{
public:
    bool load(const ModelSpec& spec, QString* error) override;
    Prediction run(const EcgRecord& record, const QVariantMap& config) override;
};

class OnnxModelRunner : public IModelRunner
{
public:
    bool load(const ModelSpec& spec, QString* error) override;
    Prediction run(const EcgRecord& record, const QVariantMap& config) override;
private:
    QString m_path;
    QByteArray m_inputName;
    QStringList m_labels;
};

class ManifestModelRegistry : public IModelRegistry
{
public:
    bool add(const QString& manifestPath) override;
    QVector<ModelSpec> models() const override;
};
