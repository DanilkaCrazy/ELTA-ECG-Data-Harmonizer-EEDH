#include "adapters/wfdb/wfdb_adapter.h"
#include <QProcess>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <cstring>

WfdbAdapter::WfdbAdapter(QString scriptPath) : m_script(std::move(scriptPath)) {}

namespace {
bool runScript(const QString& script, const QStringList& args, QString* error)
{
    QProcess process;
    process.start("python", QStringList{script} + args);
    if (!process.waitForFinished(60000)) {
        process.kill();
        process.waitForFinished(1000);
        if (error) *error = "WFDB adapter timeout";
        return false;
    }
    if (process.exitCode() != 0) {
        if (error) *error = QString::fromUtf8(process.readAllStandardError()).trimmed();
        return false;
    }
    return true;
}

AnnotationLevel toLevel(const QString& level)
{
    if (level == "RECORD") return AnnotationLevel::Record;
    if (level == "BEAT") return AnnotationLevel::Beat;
    if (level == "RHYTHM") return AnnotationLevel::Rhythm;
    if (level == "WAVEFORM") return AnnotationLevel::Waveform;
    if (level == "QUALITY") return AnnotationLevel::Quality;
    return AnnotationLevel::Event;
}
}

bool WfdbAdapter::inspect(const QString& recordPath, WfdbMetadata* out, QString* error) const
{
    QTemporaryDir dir;
    if (!dir.isValid()) { if (error) *error = "temporary dir unavailable"; return false; }
    const QString json = dir.path() + "/info.json";
    if (!runScript(m_script, {"inspect", recordPath, json}, error)) return false;
    QFile f(json);
    if (!f.open(QIODevice::ReadOnly)) { if (error) *error = "inspect output missing"; return false; }
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    out->recordName = o.value("record_name").toString();
    out->fs = o.value("fs").toDouble();
    out->channels = o.value("n_sig").toInt();
    out->samples = o.value("sig_len").toDouble();
    for (const auto& v : o.value("sig_name").toArray()) out->leads << v.toString();
    for (const auto& v : o.value("units").toArray()) out->units << v.toString();
    for (const auto& v : o.value("adc_gain").toArray()) out->gains << v.toDouble();
    for (const auto& v : o.value("adc_zero").toArray()) out->adcZero << v.toDouble();
    for (const auto& v : o.value("baseline").toArray()) out->baseline << v.toDouble();
    for (const auto& v : o.value("fmt").toArray()) out->formats << v.toString();
    for (const auto& v : o.value("comments").toArray()) out->comments << v.toString();
    return true;
}

bool WfdbAdapter::readSignalBlock(const QString& recordPath, qint64 start, qint64 count,
                                  SignalBlock* out, QString* error) const
{
    QTemporaryDir dir;
    if (!dir.isValid()) { if (error) *error = "temporary dir unavailable"; return false; }
    const QString raw = dir.path() + "/block.bin";
    if (!runScript(m_script, {"read_signal_block", recordPath,
                              QString::number(start), QString::number(count), raw}, error)) return false;
    QFile f(raw);
    if (!f.open(QIODevice::ReadOnly)) { if (error) *error = "signal block missing"; return false; }
    const QByteArray bytes = f.readAll();
    if (bytes.size() % 4 != 0) { if (error) *error = "invalid float32 block"; return false; }
    out->values.resize(bytes.size() / 4);
    std::memcpy(out->values.data(), bytes.constData(), bytes.size());
    out->start = start;
    out->count = count;
    out->channels = count > 0 ? int(out->values.size() / count) : 0;
    return true;
}

bool WfdbAdapter::readAnnotations(const QString& recordPath, qint64 start, qint64 end,
                                  QVector<WfdbAnnotationItem>* out, QString* error) const
{
    QTemporaryDir dir;
    if (!dir.isValid()) { if (error) *error = "temporary dir unavailable"; return false; }
    const QString json = dir.path() + "/ann.json";
    if (!runScript(m_script, {"read_annotations", recordPath,
                              QString::number(start), QString::number(end), json}, error)) return false;
    QFile f(json);
    if (!f.open(QIODevice::ReadOnly)) { if (error) *error = "annotation output missing"; return false; }
    const QJsonArray arr = QJsonDocument::fromJson(f.readAll()).array();
    for (const auto& v : arr) {
        const QJsonObject o = v.toObject();
        WfdbAnnotationItem item;
        if (!o.value("sample").isNull() && o.contains("sample"))
            item.sample = qint64(o.value("sample").toDouble());
        item.symbol = o.value("symbol").toString();
        item.auxNote = o.value("aux_note").toString();
        item.level = o.value("level").toString();
        item.ordinal = o.value("ordinal").toInt();
        item.sourceFile = o.value("source_file").toString();
        item.sourceSystem = o.value("source_system").toString();
        item.method = o.value("method").toString();
        out->push_back(item);
    }
    return true;
}

EcgIrRecord WfdbAdapter::readRecord(const QString& recordPath, qint64 start, qint64 end, QString* error,
                                    const QString& datasetName) const
{
    EcgIrRecord record;
    WfdbMetadata meta;
    if (!inspect(recordPath, &meta, error)) return record;
    SignalBlock block;
    if (!readSignalBlock(recordPath, start, end - start, &block, error)) return record;
    QVector<WfdbAnnotationItem> annotations;
    if (!readAnnotations(recordPath, start, end, &annotations, error)) return record;

    // Реальный SHA-256 исходных файлов (.hea/.dat/.atr), а не параметров импорта.
    QTemporaryDir manifestDir;
    const QString manifestPath = manifestDir.path() + "/manifest.json";
    if (!runScript(m_script, {"manifest", recordPath, manifestPath}, error)) return {};
    QFile mf(manifestPath);
    if (!mf.open(QIODevice::ReadOnly)) { if (error) *error = "manifest missing"; return {}; }
    record.sourceManifest = QJsonDocument::fromJson(mf.readAll()).object();
    record.ref.sourceSha256 = QByteArray::fromHex(
        record.sourceManifest.value("manifest_sha256").toString().toUtf8());
    record.ref.datasetId = deterministicDatasetUuid(datasetName);
    record.ref.sourceRecordKey = meta.recordName;
    record.comments = meta.comments;
    record.sourceSignalPath = recordPath;
    record.ref.adapterVersion = adapterVersion();
    record.representation = SourceRepresentation::NativeDigital;

    EcgSignal signal;
    signal.sourceRecordId = QUuid::createUuid();
    // Адаптер не назначает физический путь: URI формирует StorageManager по датасету и fingerprint.
    signal.storageUri.clear();
    signal.channelCount = meta.channels;
    signal.sampleCount = end - start;
    signal.nativeFs = meta.fs;
    signal.representation = "native";
    signal.sampleRepresentation = SampleRepresentation::PhysicalFloat32;
    signal.origin = SignalOrigin::Source;
    signal.importFingerprint = makeImportFingerprint(record.ref.datasetId, record.ref.sourceRecordKey,
                                                     adapterVersion(), record.ref.sourceSha256);
    record.signalList.push_back(signal);

    const qint64 samples = end - start;
    for (int c = 0; c < meta.channels; ++c) {
        EcgChannel channel;
        channel.channelIndex = c;
        channel.sourceName = meta.leads.value(c);
        channel.canonicalLead = meta.leads.value(c);
        channel.unit = meta.units.value(c);
        channel.gain = meta.gains.value(c);
        channel.adcZero = meta.adcZero.value(c);
        channel.available = true;
        channel.provenance = ChannelProvenance::Measured;
        record.channels.push_back(channel);
    }

    for (const auto& item : annotations) {
        EcgAnnotation annotation;
        annotation.sourceRecordId = QUuid::createUuid();
        annotation.level = toLevel(item.level);
        annotation.sourceCode = item.symbol;
        annotation.sourceSystem = item.sourceSystem.isEmpty() ? "MIT-BIH/atr" : item.sourceSystem;
        annotation.sampleIndex = item.sample;  // абсолютная координата исходной записи
        annotation.startSample = item.level == "RECORD" ? std::nullopt
                                                        : std::optional<qint64>(start);
        annotation.status = MappingStatus::Unmapped;
        annotation.method = item.method.isEmpty() ? "wfdb.rdann" : item.method;
        annotation.sourceFile = item.sourceFile;
        annotation.auxNote = item.auxNote;
        annotation.ordinal = item.ordinal;
        record.annotations.push_back(annotation);
    }
    return record;
}
