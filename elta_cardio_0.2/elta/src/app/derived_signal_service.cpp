#include "app/derived_signal_service.h"
#include "adapters/postgres/real_record_repository.h"
#include "analysis/signal/resampler.h"
#include "storage/hdf5/hdf5_contract.h"
#include "adapters/wfdb/wfdb_adapter.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QCryptographicHash>
#include <QUuid>

namespace {
QString safeKey(const QString& key)
{
    QString out;
    for (QChar c : key) out += (c.isLetterOrNumber() || c == '_' || c == '-') ? c : QChar('_');
    return out.left(80);
}

bool runScript(const QString& script, const QStringList& args,
               QString* error = nullptr, QByteArray* stdoutData = nullptr)
{
    QProcess p;
    p.start("python", QStringList{script} + args);
    if (!p.waitForFinished(60000)) {
        p.kill(); p.waitForFinished(1000);
        if (error) *error = "Таймаут скрипта обработки";
        return false;
    }
    if (stdoutData) *stdoutData = p.readAllStandardOutput();
    if (p.exitCode() != 0) {
        if (error) *error = QString::fromUtf8(p.readAllStandardError()).trimmed();
        return false;
    }
    return true;
}
}

DerivedSignalService::DerivedSignalService(ISignalStorage* storage, QObject* parent)
    : QObject(parent), m_storage(storage) {}

bool DerivedSignalService::createDerived(const DerivedRequest& request,
                                         DerivedOutcome* out, QString* error)
{
    if (!out) { if (error) *error = "Результат обработки обязателен"; return false; }
    *out = {};
    if (!m_storage) { if (error) *error = "Хранилище сигналов недоступно"; return false; }
    if (request.targetFs <= 0.0) { if (error) *error = "Некорректная целевая частота"; return false; }

    RealRecordRepository catalog;
    const auto summaries = catalog.summaries();
    RecordSummary source;
    for (const auto& s : summaries)
        if (s.sourceKey == request.sourceKey) { source = s; break; }
    if (source.signalId.isEmpty() || source.nativeFs <= 0.0) {
        if (error) *error = "Исходная запись не найдена: " + request.sourceKey;
        return false;
    }

    SignalReadRequest readReq;
    readReq.sourceKey = source.sourceKey;
    readReq.channels = request.channels;
    SignalReadResult block;
    if (!m_storage->readBlock(readReq, &block, error)) return false;
    if (block.samples.isEmpty()) {
        if (error) *error = "Пустой блок сигнала";
        return false;
    }

    QVector<QVector<float>> processed;
    processed.reserve(block.samples.size());
    for (const auto& ch : block.samples) {
        const bool resample = std::abs(block.samplingRateHz - request.targetFs) > 1e-6;
        processed << (resample ? resampleSignal(ch, block.samplingRateHz,
                                                request.targetFs, request.antiAlias)
                               : ch);
    }
    const qint64 samples = processed.first().size();
    for (const auto& ch : processed)
        if (ch.size() != samples) { if (error) *error = "Несовпадение длины каналов"; return false; }

    EcgIrRecord ir;
    ir.ref.datasetId = QUuid::createUuid();
    ir.ref.sourceRecordKey = source.sourceRecordKey;
    ir.ref.adapterVersion = adapterVersion();
    ir.representation = SourceRepresentation::NativeDigital;

    EcgSignal sig;
    sig.channelCount = processed.size();
    sig.sampleCount = samples;
    sig.nativeFs = request.targetFs;
    sig.representation = "derived";
    sig.origin = SignalOrigin::Derived;
    sig.sampleRepresentation = SampleRepresentation::PhysicalFloat32;
    ir.signalList.push_back(sig);
    for (int c = 0; c < processed.size(); ++c) {
        EcgChannel ch;
        ch.channelIndex = c;
        ch.sourceName = block.channelNames.value(c);
        ch.canonicalLead = block.channelNames.value(c);
        ch.unit = "mV";
        ch.gain = 1000.0;
        ch.adcZero = 0.0;
        ch.provenance = ChannelProvenance::Derived;
        ir.channels.push_back(ch);
    }

    SignalBlock signalBlock;
    signalBlock.channels = int(processed.size());
    signalBlock.count = samples;
    for (const auto& ch : processed) signalBlock.values << ch;

    const QString root = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/hdf5";
    QDir().mkpath(root);
    const QString operationId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString uri = root + "/derived/" + safeKey(source.sourceKey) + "_" +
                        safeKey(request.operation) + "_" +
                        QString::number(request.targetFs, 'f', 0) + "Hz.h5";
    QDir().mkpath(QFileInfo(uri).absolutePath());
    runScript(QStringLiteral(ELTA_IMPORT_JOURNAL_SCRIPT),
              {"stage", operationId, QUuid::createUuid().toString(QUuid::WithoutBraces),
               source.sourceRecordKey, "derived", uri, ""});

    QString contentDigest;
    bool publishedNow = false;
    if (!publishHdf5Atomically(ir, signalBlock, uri, &publishedNow, error, &contentDigest)) {
        runScript(QStringLiteral(ELTA_IMPORT_JOURNAL_SCRIPT), {"failed", operationId, *error});
        return false;
    }
    const QByteArray paramsBytes = QJsonDocument(QJsonObject{
        {"target_fs_hz", request.targetFs},
        {"source_fs_hz", block.samplingRateHz},
        {"anti_alias", request.antiAlias},
        {"channels", QJsonArray::fromStringList(block.channelNames)},
        {"operation", request.operation}}).toJson(QJsonDocument::Compact);
    const QString params = QString::fromUtf8(paramsBytes);
    const QByteArray fp = QCryptographicHash::hash(
        (source.signalId + "|" + request.operation + "|" + algorithmVersion() + "|" +
         params + "|" + contentDigest).toUtf8(),
        QCryptographicHash::Sha256);
    sig.importFingerprint = fp;
    ir.signalList[0].importFingerprint = fp;

    runScript(QStringLiteral(ELTA_IMPORT_JOURNAL_SCRIPT),
              {"verified", operationId, "", contentDigest});
    runScript(QStringLiteral(ELTA_IMPORT_JOURNAL_SCRIPT), {"published", operationId});

    QJsonObject d;
    d["input_signal_id"] = source.signalId;
    d["storage_uri"] = uri;
    d["channels"] = QJsonArray::fromStringList(block.channelNames);
    d["channel_count"] = int(processed.size());
    d["sample_count"] = samples;
    d["native_fs_hz"] = request.targetFs;
    d["import_fingerprint"] = QString::fromUtf8(fp.toHex());
    d["operation"] = request.operation;
    d["parameters"] = QJsonDocument::fromJson(paramsBytes).object();
    d["adapter_id"] = "ELTAProcessing";
    d["adapter_version"] = adapterVersion();
    d["algorithm_version"] = algorithmVersion();
    d["operation_id"] = operationId;
    d["content_sha256"] = contentDigest;
    QTemporaryDir tmpDir;
    const QString desc = tmpDir.path() + "/derived.json";
    QFile f(desc);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = "Не удалось записать дескриптор производного сигнала";
        if (publishedNow) QFile::remove(uri);
        runScript(QStringLiteral(ELTA_IMPORT_JOURNAL_SCRIPT), {"failed", operationId, *error});
        return false;
    }
    f.write(QJsonDocument(d).toJson());
    f.close();

    QByteArray outData;
    if (!runScript(QStringLiteral(ELTA_DERIVED_SIGNAL_SCRIPT), {"register", desc}, error, &outData)) {
        if (publishedNow) QFile::remove(uri);
        runScript(QStringLiteral(ELTA_IMPORT_JOURNAL_SCRIPT), {"failed", operationId, *error});
        return false;
    }
    const QJsonObject res = QJsonDocument::fromJson(outData).object();
    const QString signalId = res.value("signal_id").toString();
    out->signalId = signalId;
    out->runId = res.value("run_id").toString();
    out->storageUri = uri;
    out->channelCount = int(processed.size());
    out->sampleCount = samples;
    out->fs = request.targetFs;
    out->contentSha256 = contentDigest;
    for (const auto& s : catalog.summaries())
        if (s.signalId == signalId) { out->derivedKey = s.sourceKey; break; }
    return true;
}
