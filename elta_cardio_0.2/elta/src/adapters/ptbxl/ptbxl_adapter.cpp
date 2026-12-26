#include "adapters/ptbxl/ptbxl_adapter.h"

PtbxlAdapter::PtbxlAdapter(QString csvScript)
    : m_csvScript(std::move(csvScript)), m_session(std::make_unique<PtbxlSession>(m_csvScript)) {}

bool PtbxlAdapter::ensureSession(const QString& datasetRoot, QString* error) const
{
    if (!m_session) m_session = std::make_unique<PtbxlSession>(m_csvScript);
    return m_session->open(datasetRoot, error);
}

bool PtbxlAdapter::readMetadata(const QString& datasetRoot, int ecgId, PtbxlMetadata* out, QString* error) const
{
    if (!ensureSession(datasetRoot, error)) return false;
    return m_session->row(ecgId, out, error);
}

bool PtbxlAdapter::readMetadataBatch(const QString& datasetRoot, const QVector<int>& ids,
                                     QVector<PtbxlMetadata>* out, QString* error) const
{
    if (!ensureSession(datasetRoot, error)) return false;
    return m_session->rows(ids, out, error);
}

bool PtbxlAdapter::validateDatabase(const QString& datasetRoot, QJsonObject* out, QString* error) const
{
    if (!ensureSession(datasetRoot, error)) return false;
    return m_session->validate(out, error);
}

EcgIrRecord PtbxlAdapter::buildRecord(const QString& datasetRoot, int ecgId, const QString& variant,
                                      qint64 start, qint64 count, QString* error) const
{
    PtbxlMetadata meta;
    if (!readMetadata(datasetRoot, ecgId, &meta, error)) return {};
    return buildFromMetadata(datasetRoot, meta, variant, start, count, error);
}

bool PtbxlAdapter::buildRecords(const QString& datasetRoot, const QVector<int>& ids,
                                const QString& variant, qint64 start, qint64 count,
                                QVector<EcgIrRecord>* out, QString* error) const
{
    QVector<PtbxlMetadata> metas;
    if (!readMetadataBatch(datasetRoot, ids, &metas, error)) return false;
    for (const auto& meta : metas) {
        EcgIrRecord record = buildFromMetadata(datasetRoot, meta, variant, start, count, error);
        if (record.signalList.empty()) return false;
        out->push_back(std::move(record));
    }
    return true;
}

EcgIrRecord PtbxlAdapter::buildFromMetadata(const QString& datasetRoot, const PtbxlMetadata& meta,
                                            const QString& variant, qint64 start, qint64 count,
                                            QString* error) const
{
    EcgIrRecord record;
    const QString rel = variant == "lr" ? meta.filenameLr : meta.filenameHr;
    if (rel.isEmpty()) { if (error) *error = "signal path missing in metadata"; return {}; }
    const QString signalPath = datasetRoot + "/" + rel;

    WfdbMetadata wmeta;
    if (!m_wfdb.inspect(signalPath, &wmeta, error)) return {};
    SignalBlock block;
    if (!m_wfdb.readSignalBlock(signalPath, start, count, &block, error)) return {};

    // source_sha256 описывает исходную ЭКГ целиком (обе частотные версии + CSV),
    // поэтому hr и lr одной записи не конфликтуют на уровне ecg_source_record;
    // import_fingerprint различает представления с учётом variant.
    if (!ensureSession(datasetRoot, error)) return {};
    QJsonObject manifest;
    if (!m_session->sourceManifest(datasetRoot + "/" + meta.filenameHr,
                                   datasetRoot + "/" + meta.filenameLr,
                                   &manifest, error)) return {};

    const QUuid datasetId = deterministicDatasetUuid(datasetName(), datasetVersion());
    record.ref.datasetId = datasetId;
    record.ref.sourceRecordKey = QString::number(meta.ecgId);
    record.ref.sourceSha256 = QByteArray::fromHex(manifest.value("manifest_sha256").toString().toUtf8());
    record.ref.adapterVersion = adapterVersion();
    record.representation = SourceRepresentation::NativeDigital;
    record.sourceManifest = manifest;
    record.sourceSignalPath = signalPath;
    record.comments = wmeta.comments;

    EcgSignal signal;
    signal.sourceRecordId = QUuid::createUuid();
    signal.channelCount = wmeta.channels;
    signal.sampleCount = wmeta.channels > 0 ? qint64(block.values.size()) / wmeta.channels : 0;
    signal.nativeFs = wmeta.fs;
    signal.representation = variant;
    signal.sampleRepresentation = SampleRepresentation::PhysicalFloat32;
    signal.origin = SignalOrigin::Source;
    signal.importFingerprint = makeImportFingerprint(datasetId,
        QString("%1|%2").arg(meta.ecgId).arg(variant), adapterVersion(), record.ref.sourceSha256);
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
        // RECORD-метка относится ко всей записи, а не к нулевому отсчёту.
        annotation.status = code.value <= 0.0 ? MappingStatus::UnknownStatus : MappingStatus::Unmapped;
        annotation.sourceValue = code.value;
        annotation.sourceFile = "ptbxl_database.csv";
        annotation.method = "scp_codes";
        annotation.sourcePayload = QJsonObject{
            {"value", code.value}, {"variant", variant}, {"ecg_id", meta.ecgId},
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
