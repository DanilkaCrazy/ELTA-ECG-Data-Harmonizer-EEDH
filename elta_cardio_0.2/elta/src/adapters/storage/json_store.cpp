#include "adapters/storage/json_store.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <algorithm>

JsonExperimentStore::JsonExperimentStore(QString root) : m_root(std::move(root))
{
    QDir().mkpath(m_root);
}

QString JsonExperimentStore::pathFor(const QUuid& id) const
{
    return m_root + "/" + id.toString(QUuid::WithoutBraces) + ".json";
}

static QJsonObject predictionToJson(const Prediction& p)
{
    QJsonObject o;
    o["modelId"] = p.modelId;
    QJsonArray classes;
    for (const auto& c : p.classes) {
        QJsonObject x; x["label"] = c.label; x["probability"] = c.probability;
        classes << x;
    }
    o["classes"] = classes;
    QJsonArray attention;
    for (const auto& a : p.attention) {
        QJsonObject x; x["lead"] = a.lead; x["recordKey"] = a.recordKey; x["sampleStart"] = a.sampleStart;
        x["sampleEnd"] = a.sampleEnd; x["score"] = a.score; x["label"] = a.label;
        attention << x;
    }
    o["attention"] = attention;
    o["meta"] = QJsonObject::fromVariantMap(p.meta);
    return o;
}

static Prediction predictionFromJson(const QJsonObject& o)
{
    Prediction p;
    p.modelId = o.value("modelId").toString();
    for (const auto& v : o.value("classes").toArray()) {
        const QJsonObject x = v.toObject();
        p.classes << ClassScore{x.value("label").toString(), x.value("probability").toDouble()};
    }
    for (const auto& v : o.value("attention").toArray()) {
        const QJsonObject x = v.toObject();
        AttentionRegion a;
        a.lead = x.value("lead").toString();
        a.recordKey = x.value("recordKey").toString();
        a.sampleStart = x.value("sampleStart").toInt();
        a.sampleEnd = x.value("sampleEnd").toInt();
        a.score = x.value("score").toDouble();
        a.label = x.value("label").toString();
        p.attention << a;
    }
    p.meta = o.value("meta").toObject().toVariantMap();
    return p;
}

bool JsonExperimentStore::save(const Experiment& experiment, const QVector<Prediction>& predictions)
{
    QJsonObject o;
    o["id"] = experiment.id.toString(QUuid::WithoutBraces);
    o["name"] = experiment.name;
    o["modelId"] = experiment.modelId;
    o["version"] = experiment.version;
    QJsonArray ids;
    for (const auto& id : experiment.recordIds) ids << id.toString(QUuid::WithoutBraces);
    o["recordIds"] = ids;
    QJsonArray preds;
    for (const auto& p : predictions) preds << predictionToJson(p);
    o["predictions"] = preds;

    const QString target = pathFor(experiment.id);
    const QString temp = target + ".tmp";
    QFile f(temp);
    if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(o).toJson()) < 0) return false;
    f.flush();
    f.close();
    QFile::remove(target);
    return QFile::rename(temp, target);
}

QPair<Experiment, QVector<Prediction>> JsonExperimentStore::load(const QUuid& id)
{
    QFile f(pathFor(id));
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    Experiment e;
    e.id = QUuid(o.value("id").toString());
    e.name = o.value("name").toString();
    e.modelId = o.value("modelId").toString();
    e.version = o.value("version").toString();
    for (const auto& v : o.value("recordIds").toArray()) e.recordIds << QUuid(v.toString());
    QVector<Prediction> preds;
    for (const auto& v : o.value("predictions").toArray()) preds << predictionFromJson(v.toObject());
    return {e, preds};
}

JsonModelRegistry::JsonModelRegistry(QString root) : m_root(std::move(root))
{
    QDir().mkpath(m_root);
}

QString JsonModelRegistry::filePath() const
{
    return m_root + "/models.json";
}

static ModelSpec specFromJson(const QJsonObject& o)
{
    ModelSpec s;
    s.id = o.value("id").toString();
    s.name = o.value("name").toString();
    s.format = o.value("format").toString();
    s.path = o.value("path").toString();
    s.inputName = o.value("inputName").toString();
    for (const auto& v : o.value("inputShape").toArray()) s.inputShape << v.toInt();
    for (const auto& v : o.value("outputNames").toArray()) s.outputNames << v.toString();
    for (const auto& v : o.value("classLabels").toArray()) s.classLabels << v.toString();
    s.version = o.value("version").toString();
    return s;
}

static QJsonObject specToJson(const ModelSpec& s)
{
    QJsonObject o;
    o["id"] = s.id; o["name"] = s.name; o["format"] = s.format; o["path"] = s.path;
    o["inputName"] = s.inputName; o["version"] = s.version;
    QJsonArray shape; for (int v : s.inputShape) shape << v; o["inputShape"] = shape;
    QJsonArray outs; for (const auto& v : s.outputNames) outs << v; o["outputNames"] = outs;
    QJsonArray labels; for (const auto& v : s.classLabels) labels << v; o["classLabels"] = labels;
    return o;
}

bool JsonModelRegistry::add(const QString& manifestPath)
{
    QFile f(manifestPath);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (!o.contains("path") || !o.contains("format") || !o.contains("inputName") || !o.contains("outputNames"))
        return false;
    const ModelSpec spec = specFromJson(o);
    if (spec.id.isEmpty()) return false;
    QVector<ModelSpec> all = models();
    for (int i = 0; i < all.size(); ++i)
        if (all[i].id == spec.id) { all[i] = spec; } // de-duplicate by id
    if (!std::any_of(all.cbegin(), all.cend(), [&](const ModelSpec& s) { return s.id == spec.id; }))
        all << spec;
    QJsonArray arr;
    for (const auto& s : all) arr << specToJson(s);
    QJsonObject root; root["schema_version"] = 1; root["models"] = arr;
    QFile out(filePath());
    if (!out.open(QIODevice::WriteOnly)) return false;
    out.write(QJsonDocument(root).toJson());
    return true;
}

QVector<ModelSpec> JsonModelRegistry::models() const
{
    QFile f(filePath());
    if (!f.open(QIODevice::ReadOnly)) return {};
    QVector<ModelSpec> out;
    const QJsonArray arr = QJsonDocument::fromJson(f.readAll()).object().value("models").toArray();
    for (const auto& v : arr) out << specFromJson(v.toObject());
    return out;
}
