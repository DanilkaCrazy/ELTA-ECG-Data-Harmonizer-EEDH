#include "adapters/models/model_runners.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QProcess>
#include <algorithm>
#include <vector>
#ifdef ELTA_HAS_ONNX
#include <onnxruntime_cxx_api.h>
#endif

bool DemoModelRunner::load(const ModelSpec& spec, QString* error)
{
    if (spec.format != "demo" && spec.format.isEmpty()) {
        if (error) *error = "Демо-раннер ожидает формат demo";
        return false;
    }
    return true;
}

Prediction DemoModelRunner::run(const EcgRecord& record, const QVariantMap& config)
{
    Prediction p;
    p.modelId = "demo-model";
    p.classes << ClassScore{"AF", 0.62} << ClassScore{"N", 0.38};
    const int samples = record.signal.channels.isEmpty() ? 0 : record.signal.channels.first().size();
    const bool withAttention = config.value("attention", true).toBool();
    if (withAttention) {
        for (int i = 0; i + 1500 <= samples; i += 1500)
            p.attention << AttentionRegion{"II", i, i + 1500, 0.4 + 0.1 * (i % 3), "AF"};
    } else {
        p.meta["warnings"] = QStringList{"attention_unavailable"};
    }
    p.meta["runtime"] = "demo";
    return p;
}

bool TorchScriptPythonRunner::load(const ModelSpec& spec, QString* error)
{
    if (!QFile::exists(spec.path)) {
        if (error) *error = "Файл модели не найден: " + spec.path;
        return false;
    }
    return true;
}

Prediction TorchScriptPythonRunner::run(const EcgRecord&, const QVariantMap&)
{
    Prediction p;
    p.meta["warnings"] = QStringList{"python_runner_requires_configured_interpreter"};
    return p;
}

bool OnnxModelRunner::load(const ModelSpec& spec, QString* error)
{
#ifndef ELTA_HAS_ONNX
    if (error) *error = "ONNX Runtime не подключён к сборке (ELTA_WITH_ONNX=OFF)";
    return false;
#else
    if (!QFile::exists(spec.path)) {
        if (error) *error = "Файл ONNX-модели не найден: " + spec.path;
        return false;
    }
    m_path = spec.path;
    m_inputName = spec.inputName.isEmpty() ? QByteArray("input") : spec.inputName.toUtf8();
    m_labels = spec.classLabels;
    return true;
#endif
}

Prediction OnnxModelRunner::run(const EcgRecord& record, const QVariantMap&)
{
    Prediction p;
#ifdef ELTA_HAS_ONNX
    static Ort::Env env(ORT_LOGGING_LEVEL_WARNING, "elta_cardio");
    Ort::SessionOptions opts;
    opts.SetIntraOpNumThreads(1);
    opts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_BASIC);
    Ort::Session session(env, m_path.toStdWString().c_str(), opts);

    const size_t channels = size_t(std::max<qsizetype>(1, record.signal.channels.size()));
    const size_t samples = record.signal.channels.isEmpty() ? 0 : size_t(record.signal.channels.first().size());
    std::vector<int64_t> shape{1, int64_t(channels), int64_t(std::max<size_t>(1, samples))};
    std::vector<float> input(shape[0] * shape[1] * shape[2], 0.0f);
    for (size_t c = 0; c < channels; ++c)
        for (size_t s = 0; s < samples; ++s)
            input[c * samples + s] = record.signal.channels[int(c)].value(int(s), 0.0f);

    auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    auto tensor = Ort::Value::CreateTensor<float>(memory, input.data(), input.size(), shape.data(), shape.size());
    const char* inNames[] = {m_inputName.constData()};
    auto cpuInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    Ort::Allocator allocator(session, static_cast<const OrtMemoryInfo*>(cpuInfo));
    std::vector<Ort::AllocatedStringPtr> outHolders;
    std::vector<const char*> outNames;
    for (size_t i = 0; i < session.GetOutputCount(); ++i) {
        outHolders.push_back(session.GetOutputNameAllocated(i, allocator));
        outNames.push_back(outHolders.back().get());
    }
    auto outputs = session.Run(Ort::RunOptions{}, inNames, &tensor, 1, outNames.data(), outNames.size());
    if (!outputs.empty()) {
        const float* logits = outputs[0].GetTensorData<float>();
        const auto n = outputs[0].GetTensorTypeAndShapeInfo().GetElementCount();
        for (size_t i = 0; i < n && i < size_t(m_labels.size()); ++i)
            p.classes << ClassScore{m_labels[int(i)], double(logits[i])};
    }
    if (outputs.size() > 1) {
        const float* weights = outputs[1].GetTensorData<float>();
        const auto n = outputs[1].GetTensorTypeAndShapeInfo().GetElementCount();
        const int window = std::max(1, int(samples / std::max<size_t>(1, n)));
        for (size_t i = 0; i < n; ++i)
            p.attention << AttentionRegion{"II", int(i) * window, int((i + 1) * window), double(weights[i]), "attention"};
    }
    p.meta["runtime"] = "onnxruntime-1.32.0";
#else
    p.meta["warnings"] = QStringList{"onnx_runner_not_implemented_in_this_build"};
#endif
    return p;
}

bool ManifestModelRegistry::add(const QString& manifestPath)
{
    QFile f(manifestPath);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (!o.contains("path") || !o.contains("format") || !o.contains("inputName") || !o.contains("outputNames"))
        return false;
    return true;
}

QVector<ModelSpec> ManifestModelRegistry::models() const
{
    return {};
}
