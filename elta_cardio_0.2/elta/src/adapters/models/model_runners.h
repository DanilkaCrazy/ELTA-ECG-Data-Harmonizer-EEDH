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
private:
    ModelSpec m_spec;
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
    QString m_logitName;
    QString m_attentionName;
};

class ManifestModelRegistry : public IModelRegistry
{
public:
    bool add(const QString& manifestPath) override;
    QVector<ModelSpec> models() const override;
private:
    class JsonModelRegistry* m_delegate = nullptr;
};
