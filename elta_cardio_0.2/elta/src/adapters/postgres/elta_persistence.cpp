#include "adapters/postgres/elta_persistence.h"
#include <QProcess>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>

EltaPersistence::EltaPersistence(QString scriptPath) : m_script(std::move(scriptPath)) {}

namespace {
bool runPersistence(const QString& script, const QStringList& args, QString* error, QByteArray* stdoutData = nullptr)
{
    QProcess process;
    process.start("python", QStringList{script} + args);
    if (!process.waitForFinished(60000)) {
        process.kill();
        process.waitForFinished(1000);
        if (error) *error = "PostgreSQL persistence timeout";
        return false;
    }
    if (stdoutData) *stdoutData = process.readAllStandardOutput();
    if (process.exitCode() != 0) {
        if (error) *error = QString::fromUtf8(process.readAllStandardError()).trimmed();
        return false;
    }
    return true;
}
}

bool EltaPersistence::importRecord(const EcgIrRecord& record, const PersistenceOptions& options,
                                   const QString& storageUri, QString* error) const
{
    if (record.signalList.empty()) { if (error) *error = "record has no signal"; return false; }
    const auto& signal = record.signalList.front();
    QJsonObject o;
    o["dataset_id"] = record.ref.datasetId.toString(QUuid::WithoutBraces);
    o["source_record_id"] = signal.sourceRecordId.toString(QUuid::WithoutBraces);
    o["signal_id"] = signal.signalId.toString(QUuid::WithoutBraces);
    o["dataset_name"] = options.datasetName;
    o["dataset_version"] = options.datasetVersion;
    o["adapter_id"] = "WFDBAdapter";
    o["adapter_version"] = record.ref.adapterVersion;
    o["cdm_profile"] = options.cdmProfile;
    o["source_record_key"] = record.ref.sourceRecordKey;
    o["subject_key"] = options.subjectKey;
    o["source_sha256"] = QString::fromUtf8(record.ref.sourceSha256.toHex());
    o["source_representation"] = toDbString(record.representation);
    o["storage_uri"] = storageUri;
    o["channel_count"] = signal.channelCount;
    o["sample_count"] = signal.sampleCount;
    o["native_fs_hz"] = signal.nativeFs.has_value() ? QJsonValue(*signal.nativeFs) : QJsonValue::Null;
    o["sample_representation"] = toDbString(signal.sampleRepresentation);
    o["origin"] = toDbString(signal.origin);
    o["axis_order"] = signal.axisOrder;
    o["import_fingerprint"] = QString::fromUtf8(signal.importFingerprint.toHex());

    QJsonArray channels;
    for (const auto& ch : record.channels) {
        QJsonObject c;
        c["index"] = ch.channelIndex;
        c["source_name"] = ch.sourceName;
        c["canonical_lead"] = ch.canonicalLead;
        c["unit"] = ch.unit;
        c["gain"] = ch.gain.has_value() ? QJsonValue(*ch.gain) : QJsonValue::Null;
        c["adc_zero"] = ch.adcZero.has_value() ? QJsonValue(*ch.adcZero) : QJsonValue::Null;
        c["available"] = ch.available;
        c["provenance"] = toDbString(ch.provenance);
        channels << c;
    }
    o["channels"] = channels;

    QJsonArray annotations;
    for (const auto& a : record.annotations) {
        QJsonObject x;
        x["level"] = toDbString(a.level);
        x["source_code"] = a.sourceCode;
        x["source_system"] = a.sourceSystem;
        x["sample_index"] = a.sampleIndex.has_value() ? QJsonValue(qint64(*a.sampleIndex)) : QJsonValue::Null;
        x["method"] = a.method;
        annotations << x;
    }
    o["annotations"] = annotations;
    o["provenance"] = QJsonObject{{"adapter", "WFDBAdapter"}, {"version", record.ref.adapterVersion}};

    QTemporaryDir dir;
    if (!dir.isValid()) { if (error) *error = "temporary dir unavailable"; return false; }
    const QString path = dir.path() + "/import.json";
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) { if (error) *error = "cannot write descriptor"; return false; }
    f.write(QJsonDocument(o).toJson());
    f.close();
    return runPersistence(m_script, {"import", path}, error);
}

bool EltaPersistence::verify(const QString& datasetName, const QString& sourceRecordKey,
                             const QByteArray& fingerprint, PersistenceCounts* out, QString* error) const
{
    QByteArray stdoutData;
    if (!runPersistence(m_script, {"verify", datasetName, sourceRecordKey,
                                   QString::fromUtf8(fingerprint.toHex())}, error, &stdoutData)) return false;
    const QJsonObject o = QJsonDocument::fromJson(stdoutData).object();
    out->signalCount = o.value("signals").toInt();
    out->channels = o.value("channels").toInt();
    out->annotations = o.value("annotations").toInt();
    out->provenanceCount = o.value("provenance").toInt();
    return true;
}
