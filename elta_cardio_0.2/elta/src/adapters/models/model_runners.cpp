#include "adapters/models/model_runners.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QProcess>
#include "adapters/storage/json_store.h"
#include <algorithm>
#include <vector>
#ifdef ELTA_HAS_ONNX
#include <onnxruntime_cxx_api.h>
#endif

bool DemoModelRunner::load(const ModelSpec& spec, QString* error)
{
    if (!spec.format.isEmpty() && spec.format != "demo") {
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
            p.attention << AttentionRegion{"II", record.sourceKey, i, i + 1500, 0.4 + 0.1 * (i % 3), "AF"};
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
    m_spec = spec;
    return true;
}

Prediction TorchScriptPythonRunner::run(const EcgRecord& record, const QVariantMap& config)
{
    Prediction p;
    p.modelId = m_spec.id;
    QJsonObject request;
    request["record"] = record.sourceKey;
    request["fs"] = record.signal.nativeFs;
    request["leads"] = QJsonArray::fromStringList([&] {
        QStringList leads;
        for (const auto& c : record.channels) leads << c.canonicalLead;
        return leads;
    }());
    request["config"] = QJsonObject::fromVariantMap(config);
    const QString temp = QDir::tempPath() + "/elta_request_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".json";
    QFile f(temp);
    if (!f.open(QIODevice::WriteOnly)) { p.meta["warnings"] = QStringList{"python_request_write_failed"}; return p; }
    f.write(QJsonDocument(request).toJson());
    f.close();
    const QString script = QCoreApplication::applicationDirPath() + "/python/elta_model_runner.py";
    QProcess process;
    process.start("python", {script, m_spec.path, temp});
    if (!process.waitForFinished(10000)) {
        process.kill();
        process.waitForFinished(1000);
        QFile::remove(temp);
        p.meta["warnings"] = QStringList{"python_runner_timeout"};
        return p;
    }
    const QJsonObject response = QJsonDocument::fromJson(process.readAllStandardOutput()).object();
    QFile::remove(temp);
    if (response.isEmpty()) { p.meta["warnings"] = QStringList{"python_runner_empty_response"}; return p; }
    for (const auto& v : response.value("classes").toArray()) {
        const QJsonObject x = v.toObject();
        p.classes << ClassScore{x.value("label").toString(), x.value("probability").toDouble()};
    }
    p.meta = response.value("meta").toObject().toVariantMap();
    p.meta["runtime"] = "python";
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
    m_logitName = spec.outputNames.value(0);
    m_attentionName = spec.outputNames.value(1);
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
    auto outputIndex = [&](const QString& name) -> size_t {
        for (size_t i = 0; i < outNames.size(); ++i)
            if (name == QString::fromUtf8(outNames[i])) return i;
        return size_t(-1);
    };
    const size_t logitIdx = m_logitName.isEmpty() ? 0 : outputIndex(m_logitName);
    if (logitIdx != size_t(-1) && logitIdx < outputs.size()) {
        const auto& tensor = outputs[logitIdx];
        const float* logits = tensor.GetTensorData<float>();
        const auto n = tensor.GetTensorTypeAndShapeInfo().GetElementCount();
        double maxLogit = -1e30;
        for (size_t i = 0; i < n; ++i) maxLogit = std::max(maxLogit, double(logits[i]));
        double sum = 0.0;
        QVector<double> expValues;
        for (size_t i = 0; i < n; ++i) { const double e = std::exp(double(logits[i]) - maxLogit); expValues << e; sum += e; }
        for (size_t i = 0; i < n && i < size_t(m_labels.size()); ++i)
            p.classes << ClassScore{m_labels[int(i)], sum > 0 ? expValues[int(i)] / sum : 0.0};
    }
    const size_t attIdx = m_attentionName.isEmpty() ? outputIndex("attention") : outputIndex(m_attentionName);
    if (attIdx != size_t(-1) && attIdx < outputs.size()) {
        const auto& tensor = outputs[attIdx];
        const float* weights = tensor.GetTensorData<float>();
        const auto n = tensor.GetTensorTypeAndShapeInfo().GetElementCount();
        const int window = std::max(1, int(samples / std::max<size_t>(1, n)));
        for (size_t i = 0; i < n; ++i)
            p.attention << AttentionRegion{"II", "", int(i) * window, int((i + 1) * window), double(weights[i]), "attention"};
    } else {
        p.meta["warnings"] = QStringList{"attention_unavailable"};
    }
    p.meta["runtime"] = "onnxruntime-1.32.0";
#else
    p.meta["warnings"] = QStringList{"onnx_runner_not_implemented_in_this_build"};
#endif
    return p;
}

bool ManifestModelRegistry::add(const QString& manifestPath)
{
    static JsonModelRegistry registry;
    m_delegate = &registry;
    return registry.add(manifestPath);
}

QVector<ModelSpec> ManifestModelRegistry::models() const
{
    static JsonModelRegistry registry;
    return registry.models();
}
