#include "adapters/postgres/elta_persistence.h"
#include <QProcess>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QCryptographicHash>

EltaPersistence::EltaPersistence(QString scriptPath) : m_script(std::move(scriptPath)) {}

namespace {
QUuid deterministicUuid(const QString& name)
{
    const QByteArray hash = QCryptographicHash::hash(name.toUtf8(), QCryptographicHash::Sha1);
    QByteArray bytes = hash.left(16);
    bytes[6] = char((bytes[6] & 0x0f) | 0x50); // version 5
    bytes[8] = char((bytes[8] & 0x3f) | 0x80); // RFC 4122 variant
    return QUuid::fromRfc4122(bytes);
}

QString adapterIdFromVersion(const QString& version)
{
    if (version.startsWith("wfdb-python", Qt::CaseInsensitive)) return "WFDBAdapter";
    const int dash = version.lastIndexOf('-');
    return dash > 0 ? version.left(dash) : version;
}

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
                                   const QString& storageUri, QString* error,
                                   const QString& operationId) const
{
    if (record.signalList.empty()) { if (error) *error = "record has no signal"; return false; }
    const auto& signal = record.signalList.front();
    QJsonObject o;
    o["dataset_id"] = deterministicDatasetUuid(options.datasetName, options.datasetVersion).toString(QUuid::WithoutBraces);
    o["source_record_id"] = deterministicUuid(
        options.datasetName + "|" + options.datasetVersion + "|" + record.ref.sourceRecordKey + "|" + record.ref.adapterVersion)
        .toString(QUuid::WithoutBraces);
    const QString adapterId = adapterIdFromVersion(record.ref.adapterVersion);
    // signal_id детерминирован по fingerprint: повторный импорт свежего ECG-IR
    // не создаёт дубликат provenance и не оставляет «осиротевших» записей.
    o["signal_id"] = deterministicUuid(
        options.datasetName + "|" + options.datasetVersion + "|" +
        record.ref.sourceRecordKey + "|" + record.ref.adapterVersion + "|" +
        signal.importFingerprint.toHex()).toString(QUuid::WithoutBraces);
    o["dataset_name"] = options.datasetName;
    o["dataset_version"] = options.datasetVersion;
    o["adapter_id"] = adapterId;
    o["adapter_version"] = record.ref.adapterVersion;
    o["cdm_profile"] = options.cdmProfile;
    o["source_record_key"] = record.ref.sourceRecordKey;
    o["subject_key"] = options.subjectKey.isEmpty() && record.membership.has_value()
                           ? record.membership->subjectKey
                           : options.subjectKey;
    o["source_sha256"] = QString::fromUtf8(record.ref.sourceSha256.toHex());
    o["source_representation"] = toDbString(record.representation);
    o["storage_uri"] = storageUri;
    if (!operationId.isEmpty()) o["operation_id"] = operationId;
    o["channel_count"] = signal.channelCount;
    o["sample_count"] = signal.sampleCount;
    o["native_fs_hz"] = signal.nativeFs.has_value() ? QJsonValue(*signal.nativeFs) : QJsonValue::Null;
    o["representation"] = signal.representation.isEmpty() ? QString("native") : signal.representation;
    o["sample_representation"] = toDbString(signal.sampleRepresentation);
    o["origin"] = toDbString(signal.origin);
    o["axis_order"] = signal.axisOrder;
    o["import_fingerprint"] = QString::fromUtf8(signal.importFingerprint.toHex());
    o["omop_procedure_occurrence_id"] = signal.omopProcedureOccurrenceId.has_value()
                                            ? QJsonValue(qint64(*signal.omopProcedureOccurrenceId))
                                            : QJsonValue::Null;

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
        x["start_sample"] = a.startSample.has_value() ? QJsonValue(qint64(*a.startSample)) : QJsonValue::Null;
        x["method"] = a.method;
        x["mapping_status"] = toDbString(a.status);
        x["source_file"] = a.sourceFile;
        x["ordinal"] = a.ordinal;
        x["aux_note"] = a.auxNote;
        x["source_value"] = a.sourceValue.has_value() ? QJsonValue(*a.sourceValue) : QJsonValue::Null;
        x["source_payload"] = a.sourcePayload;
        annotations << x;
    }
    o["annotations"] = annotations;
    if (record.split.has_value() && record.membership.has_value()) {
        QJsonObject sp;
        sp["name"] = record.split->name;
        sp["version"] = record.split->version;
        sp["source"] = record.split->source;
        o["split"] = sp;
        QJsonObject mb;
        mb["subject_key"] = record.membership->subjectKey;
        mb["fold"] = record.membership->fold;
        mb["partition"] = record.membership->partition;
        o["membership"] = mb;
    }
    o["provenance"] = QJsonObject{{"adapter", adapterId},
                                  {"version", record.ref.adapterVersion},
                                  {"source_manifest", record.sourceManifest},
                                  {"comments", QJsonValue(QJsonArray::fromStringList(record.comments))}};

    QTemporaryDir dir;
    if (!dir.isValid()) { if (error) *error = "temporary dir unavailable"; return false; }
    const QString path = dir.path() + "/import.json";
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) { if (error) *error = "cannot write descriptor"; return false; }
    f.write(QJsonDocument(o).toJson());
    f.close();
    return runPersistence(m_script, {"import", path}, error);
}

bool EltaPersistence::clean(const QString& datasetName, QString* error) const
{
    return runPersistence(m_script, {"clean", datasetName}, error);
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
    out->storageUri = o.value("storage_uri").toString();
    out->recordLevelAnnotations = o.value("record_level").toInt();
    out->splitRows = o.value("split_rows").toInt();
    out->subjectKey = o.value("subject_key").toString();
    const QJsonObject sp = o.value("split").toObject();
    out->splitName = sp.value("name").toString();
    out->splitSubjectKey = sp.value("subject_key").toString();
    out->splitFold = sp.value("fold").toInt();
    out->splitPartition = sp.value("partition").toString();
    return true;
}
