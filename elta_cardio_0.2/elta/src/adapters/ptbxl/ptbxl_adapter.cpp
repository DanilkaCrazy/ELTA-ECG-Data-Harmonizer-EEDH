#include "adapters/ptbxl/ptbxl_adapter.h"
#include <QProcess>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>

PtbxlAdapter::PtbxlAdapter(QString csvScript) : m_csvScript(std::move(csvScript)) {}

namespace {
bool runCsv(const QString& script, const QStringList& args, QString* error, QByteArray* stdoutData = nullptr)
{
    QProcess process;
    process.start("python", QStringList{script} + args);
    if (!process.waitForFinished(60000)) {
        process.kill(); process.waitForFinished(1000);
        if (error) *error = "PTB-XL CSV reader timeout";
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

bool PtbxlAdapter::readMetadata(const QString& datasetRoot, int ecgId, PtbxlMetadata* out, QString* error) const
{
    QTemporaryDir dir;
    const QString rowPath = dir.path() + "/row.json";
    const QString dbCsv = datasetRoot + "/ptbxl_database.csv";
    if (!runCsv(m_csvScript, {"row", dbCsv, QString::number(ecgId), rowPath}, error)) return false;
    QFile f(rowPath);
    if (!f.open(QIODevice::ReadOnly)) { if (error) *error = "PTB-XL row missing"; return false; }
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    out->ecgId = o.value("ecg_id").toInt();
    out->patientId = o.value("patient_id").toInt();
    out->fold = o.value("strat_fold").toInt();
    out->age = o.value("age").toString();
    out->sex = o.value("sex").toString();
    out->filenameHr = o.value("filename_hr").toString();
    out->filenameLr = o.value("filename_lr").toString();

    const QString statements = datasetRoot + "/scp_statements.csv";
    for (const auto& v : o.value("scp_codes").toArray()) {
        const QJsonObject c = v.toObject();
        PtbxlCode code;
        code.code = c.value("code").toString();
        code.value = c.value("value").toDouble();
        const QString stmtPath = dir.path() + "/stmt_" + code.code + ".json";
        if (runCsv(m_csvScript, {"statement", statements, code.code, stmtPath}, error)) {
            QFile sf(stmtPath);
            if (sf.open(QIODevice::ReadOnly)) {
                const QJsonObject s = QJsonDocument::fromJson(sf.readAll()).object();
                code.diagnosticClass = s.value("diagnostic_class").toString();
                code.diagnosticSubclass = s.value("diagnostic_subclass").toString();
                code.statementCategory = s.value("statement_category").toString();
                code.description = s.value("description").toString();
            }
        }
        out->codes.push_back(code);
    }
    return true;
}

bool PtbxlAdapter::validateDatabase(const QString& datasetRoot, QJsonObject* out, QString* error) const
{
    QTemporaryDir dir;
    const QString report = dir.path() + "/validate.json";
    if (!runCsv(m_csvScript, {"validate", datasetRoot + "/ptbxl_database.csv", report}, error)) return false;
    QFile f(report);
    if (!f.open(QIODevice::ReadOnly)) { if (error) *error = "validation report missing"; return false; }
    *out = QJsonDocument::fromJson(f.readAll()).object();
    return true;
}

EcgIrRecord PtbxlAdapter::buildRecord(const QString& datasetRoot, int ecgId, const QString& variant,
                                      qint64 start, qint64 count, QString* error) const
{
    EcgIrRecord record;
    PtbxlMetadata meta;
    if (!readMetadata(datasetRoot, ecgId, &meta, error)) return {};
    const QString rel = variant == "lr" ? meta.filenameLr : meta.filenameHr;
    if (rel.isEmpty()) { if (error) *error = "signal path missing in metadata"; return {}; }
    const QString signalPath = datasetRoot + "/" + rel;

    WfdbMetadata wmeta;
    if (!m_wfdb.inspect(signalPath, &wmeta, error)) return {};
    SignalBlock block;
    if (!m_wfdb.readSignalBlock(signalPath, start, count, &block, error)) return {};

    // Манифест исходных файлов сигнала и CSV-метаданных.
    QTemporaryDir dir;
    const QString manifestPath = dir.path() + "/manifest.json";
    if (!runCsv(m_csvScript, {"signal_manifest", signalPath, datasetRoot + "/ptbxl_database.csv",
                              datasetRoot + "/scp_statements.csv", manifestPath}, error)) return {};
    QFile mf(manifestPath);
    QJsonObject manifest;
    if (mf.open(QIODevice::ReadOnly)) manifest = QJsonDocument::fromJson(mf.readAll()).object();

    const QUuid datasetId = deterministicDatasetUuid(datasetName(), datasetVersion());
    record.ref.datasetId = datasetId;
    record.ref.sourceRecordKey = QString::number(ecgId);
    record.ref.sourceSha256 = QByteArray::fromHex(manifest.value("manifest_sha256").toString().toUtf8());
    record.ref.adapterVersion = adapterVersion();
    record.representation = SourceRepresentation::NativeDigital;
    record.sourceManifest = manifest;
    record.comments = wmeta.comments;

    EcgSignal signal;
    signal.sourceRecordId = QUuid::createUuid();
    signal.channelCount = wmeta.channels;
    signal.sampleCount = wmeta.channels > 0
                             ? qint64(block.values.size()) / wmeta.channels
                             : 0;
    signal.nativeFs = wmeta.fs;
    signal.sampleRepresentation = SampleRepresentation::PhysicalFloat32;
    signal.origin = SignalOrigin::Source;
    signal.importFingerprint = makeImportFingerprint(datasetId,
        QString("%1|%2").arg(ecgId).arg(variant), adapterVersion(), record.ref.sourceSha256);
    record.signalList.push_back(signal);

    for (int c = 0; c < wmeta.channels; ++c) {
        EcgChannel channel;
        channel.channelIndex = c;
        channel.sourceName = wmeta.leads.value(c);
        channel.canonicalLead = wmeta.leads.value(c);
        channel.unit = wmeta.units.value(c);
        channel.gain = wmeta.gains.value(c);
        channel.adcZero = wmeta.adcZero.value(c);
        channel.available = true;
        channel.provenance = ChannelProvenance::Measured;
        record.channels.push_back(channel);
    }

    for (const auto& code : meta.codes) {
        EcgAnnotation annotation;
        annotation.level = AnnotationLevel::Record;
        annotation.sourceCode = code.code;
        annotation.sourceSystem = "PTB-XL/SCP-ECG";
        annotation.sampleIndex = 0;
        annotation.startSample = 0;
        annotation.status = code.value <= 0.0 ? MappingStatus::UnknownStatus : MappingStatus::Unmapped;
        annotation.sourceValue = code.value;
        annotation.sourceFile = "ptbxl_database.csv";
        annotation.method = "scp_codes";
        annotation.sourcePayload = QJsonObject{
            {"value", code.value}, {"variant", variant}, {"ecg_id", ecgId},
            {"diagnostic_class", code.diagnosticClass}, {"diagnostic_subclass", code.diagnosticSubclass},
            {"statement_category", code.statementCategory}, {"description", code.description}};
        record.annotations.push_back(annotation);
    }

    DatasetSplit split;
    split.name = "PTB-XL-official";
    split.version = datasetVersion();
    split.source = "ptbxl_database.csv";
    record.split = split;
    SplitMembership membership;
    membership.subjectKey = QString::number(meta.patientId);
    membership.fold = meta.fold;
    membership.partition = meta.fold <= 8 ? "TRAIN" : (meta.fold == 9 ? "VALIDATION" : "TEST");
    record.membership = membership;
    return record;
}
