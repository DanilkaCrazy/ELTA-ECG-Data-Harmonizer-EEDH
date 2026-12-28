#include "adapters/postgres/real_record_repository.h"
#include <QProcess>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonParseError>
#include <QFile>
#include <QSet>
#include <QDataStream>

namespace {
bool runCatalog(const QString& script, const QStringList& args, QString* error, QString* stderrOut = nullptr)
{
    QProcess process;
    process.start("python", QStringList{script} + args);
    if (!process.waitForFinished(60000)) {
        process.kill();
        process.waitForFinished(1000);
        if (error) *error = "Таймаут обращения к хранилищу";
        return false;
    }
    const QString err = QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (stderrOut) *stderrOut = err;
    if (process.exitCode() != 0) {
        if (error) *error = err.isEmpty() ? "Ошибка обращения к хранилищу" : err;
        return false;
    }
    return true;
}

RecordSummary parseSummary(const QJsonObject& o)
{
    RecordSummary s;
    s.sourceKey = o.value("sourceKey").toString();
    s.datasetName = o.value("datasetName").toString();
    s.datasetVersion = o.value("datasetVersion").toString();
    s.signalId = o.value("signalId").toString();
    s.sourceRecordId = o.value("sourceRecordId").toString();
    s.sourceRecordKey = o.value("sourceRecordKey").toString();
    s.subjectKey = o.value("subjectKey").toString();
    s.representation = o.value("representation").toString();
    s.nativeFs = o.value("nativeFs").toDouble();
    s.channelCount = o.value("channelCount").toInt();
    s.sampleCount = o.value("sampleCount").toVariant().toLongLong();
    s.annotationCount = o.value("annotationCount").toInt();
    s.recordLevelAnnotations = o.value("recordLevelAnnotations").toInt();
    s.provenanceCount = o.value("provenanceCount").toInt();
    s.mappingStatus = o.value("mappingStatus").toString();
    s.storageUri = o.value("storageUri").toString();
    s.storageAvailable = o.value("storageAvailable").toBool(true);
    s.sourceSha256 = o.value("sourceSha256").toString();
    s.importFingerprint = o.value("importFingerprint").toString();
    s.adapterVersion = o.value("adapterVersion").toString();
    s.splitName = o.value("splitName").toString();
    s.splitFold = o.value("splitFold").toInt();
    s.splitPartition = o.value("splitPartition").toString();
    return s;
}
}

RealRecordRepository::RealRecordRepository(QString catalogScript)
    : m_catalogScript(std::move(catalogScript)) {}

QStringList RealRecordRepository::catalogArgs(const QStringList& args) const
{
    QStringList full = args;
    if (!m_datasetFilter.isEmpty()) full << m_datasetFilter;
    return full;
}

bool RealRecordRepository::fetchSummaries(QVector<RecordSummary>* out, QString* error,
                                          int* missingHdf5) const
{
    if (missingHdf5) *missingHdf5 = 0;
    QTemporaryDir dir;
    const QString path = dir.path() + "/catalog.json";
    QString rawError;
    if (!runCatalog(m_catalogScript, catalogArgs({"list", path}), &rawError)) {
        if (error) {
            const bool pgDown = rawError.contains("connection failed", Qt::CaseInsensitive) ||
                                rawError.contains("OperationalError", Qt::CaseInsensitive) ||
                                rawError.contains("Connection refused", Qt::CaseInsensitive);
            *error = (pgDown ? QString("PG_UNAVAILABLE: ") : QString("CATALOG_ERROR: ")) + rawError;
        }
        return false;
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = "CATALOG_ERROR: файл каталога недоступен";
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
        if (error) *error = "CATALOG_JSON_INVALID: " + parseError.errorString();
        return false;
    }
    out->clear();
    int missing = 0;
    for (const auto& v : doc.array()) {
        const QJsonObject o = v.toObject();
        if (!o.contains("sourceKey") || !o.contains("datasetName") || !o.contains("storageUri")) {
            if (error) *error = "CATALOG_JSON_INVALID: отсутствуют обязательные поля записи";
            return false;
        }
        RecordSummary s = parseSummary(o);
        if (!s.storageAvailable) ++missing;
        out->push_back(s);
    }
    if (missingHdf5) *missingHdf5 = missing;
    return true;
}

QVector<RecordSummary> RealRecordRepository::summaries() const
{
    QVector<RecordSummary> out;
    QString error;
    if (!fetchSummaries(&out, &error)) return {};
    return out;
}

QVector<DatasetInfo> RealRecordRepository::datasets() const
{
    QHash<QString, DatasetInfo> map;
    QSet<QString> uniqueRecords;
    for (const auto& s : summaries()) {
        auto& d = map[s.datasetName];
        if (d.name.isEmpty()) {
            d.name = s.datasetName;
            d.version = s.datasetVersion;
            d.adapterVersion = s.adapterVersion;
        }
        ++d.signalCount;
        const QString id = s.sourceRecordId.isEmpty() ? s.sourceRecordKey : s.sourceRecordId;
        uniqueRecords.insert(s.datasetName + "|" + s.datasetVersion + "|" + id);
    }
    for (const auto& key : uniqueRecords)
        map[key.section('|', 0, 0)].recordCount++;
    return map.values().toVector();
}

QVector<EcgRecord> RealRecordRepository::records() const
{
    // Метаданные без загрузки сигналов: тяжёлые массивы читаются через loadSignal.
    QVector<EcgRecord> out;
    for (const auto& s : summaries()) {
        EcgRecord r;
        r.sourceKey = s.sourceKey;
        r.datasetId = s.datasetName;
        r.sourcePath = s.storageUri;
        r.signal.nativeFs = s.nativeFs;
        out << r;
    }
    return out;
}

bool RealRecordRepository::loadSignal(const QString& key, EcgRecord* out, QString* error) const
{
    QTemporaryDir dir;
    const QString meta = dir.path() + "/meta.json";
    const QString raw = dir.path() + "/samples.bin";
    if (!runCatalog(m_catalogScript, catalogArgs({"load", key, meta, raw}), error)) return false;
    QFile mf(meta);
    if (!mf.open(QIODevice::ReadOnly)) { if (error) *error = "Метаданные сигнала недоступны"; return false; }
    const QJsonObject o = QJsonDocument::fromJson(mf.readAll()).object();
    EcgRecord r;
    r.sourceKey = key;
    r.datasetId = o.value("datasetName").toString();
    r.sourcePath = o.value("storageUri").toString();
    r.signal.nativeFs = o.value("nativeFs").toDouble();
    for (const auto& v : o.value("channels").toArray()) {
        const QJsonObject c = v.toObject();
        Channel ch;
        ch.index = c.value("index").toInt();
        ch.sourceName = c.value("sourceName").toString();
        ch.canonicalLead = c.value("canonicalLead").toString();
        ch.unit = c.value("unit").toString();
        ch.gain = c.value("gain").toDouble();
        ch.adcZero = c.value("adcZero").toDouble();
        r.channels << ch;
    }
    const int channels = o.value("shape").toArray().size() > 0
                             ? o.value("shape").toArray()[0].toInt()
                             : r.channels.size();
    const qint64 samples = o.value("shape").toArray().size() > 1
                               ? o.value("shape").toArray()[1].toVariant().toLongLong()
                               : 0;
    QFile rf(raw);
    if (!rf.open(QIODevice::ReadOnly)) { if (error) *error = "Массив сигнала недоступен"; return false; }
    QDataStream ds(&rf);
    ds.setByteOrder(QDataStream::LittleEndian);
    ds.setFloatingPointPrecision(QDataStream::SinglePrecision);
    r.signal.channels.resize(channels);
    for (int c = 0; c < channels; ++c) {
        auto& vec = r.signal.channels[c];
        vec.resize(int(samples));
        for (qint64 i = 0; i < samples; ++i) {
            float v = 0.0f;
            ds >> v;
            vec[int(i)] = v;
        }
    }
    *out = std::move(r);
    return true;
}

bool RealRecordRepository::removeByKey(const QString& key)
{
    QString error;
    return runCatalog(m_catalogScript, catalogArgs({"remove", key}), &error);
}

bool RealRecordRepository::probe(QString* error) const
{
    QTemporaryDir dir;
    QString stderrOut;
    return runCatalog(m_catalogScript, {"list", dir.path() + "/probe.json"}, error, &stderrOut);
}
