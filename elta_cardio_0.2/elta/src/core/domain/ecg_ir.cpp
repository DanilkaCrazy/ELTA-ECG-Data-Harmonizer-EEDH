#include "core/domain/ecg_ir.h"
#include <QCryptographicHash>

QUuid deterministicDatasetUuid(const QString& datasetName, const QString& datasetVersion)
{
    const QByteArray hash = QCryptographicHash::hash(
        (datasetName + "|" + datasetVersion).toUtf8(), QCryptographicHash::Sha1);
    QByteArray bytes = hash.left(16);
    bytes[6] = char((bytes[6] & 0x0f) | 0x50);
    bytes[8] = char((bytes[8] & 0x3f) | 0x80);
    return QUuid::fromRfc4122(bytes);
}

QByteArray makeImportFingerprint(const QUuid& datasetId, const QString& sourceRecordKey,
                                 const QString& adapterVersion, const QByteArray& sourceSha256)
{
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(datasetId.toString(QUuid::WithoutBraces).toUtf8());
    hash.addData("|");
    hash.addData(sourceRecordKey.toUtf8());
    hash.addData("|");
    hash.addData(adapterVersion.toUtf8());
    hash.addData("|");
    hash.addData(sourceSha256);
    return hash.result();
}

QString toDbString(SourceRepresentation value)
{
    switch (value) {
    case SourceRepresentation::NativeDigital: return "NATIVE_DIGITAL";
    case SourceRepresentation::DigitizedFromImage: return "DIGITIZED_FROM_IMAGE";
    case SourceRepresentation::Synthetic: return "SYNTHETIC";
    }
    return {};
}

QString toDbString(SampleRepresentation value)
{
    switch (value) {
    case SampleRepresentation::RawDigitalInt16: return "RAW_DIGITAL_INT16";
    case SampleRepresentation::PhysicalFloat32: return "PHYSICAL_FLOAT32";
    }
    return {};
}

QString toDbString(SignalOrigin value)
{
    switch (value) {
    case SignalOrigin::Source: return "SOURCE";
    case SignalOrigin::Derived: return "DERIVED";
    case SignalOrigin::Reconstructed: return "RECONSTRUCTED";
    }
    return {};
}

QString toDbString(ChannelProvenance value)
{
    switch (value) {
    case ChannelProvenance::Measured: return "MEASURED";
    case ChannelProvenance::Derived: return "DERIVED";
    case ChannelProvenance::Reconstructed: return "RECONSTRUCTED";
    }
    return {};
}

QString toDbString(AnnotationLevel value)
{
    switch (value) {
    case AnnotationLevel::Record: return "RECORD";
    case AnnotationLevel::Rhythm: return "RHYTHM";
    case AnnotationLevel::Beat: return "BEAT";
    case AnnotationLevel::Waveform: return "WAVEFORM";
    case AnnotationLevel::Event: return "EVENT";
    case AnnotationLevel::Quality: return "QUALITY";
    }
    return {};
}

QString toDbString(MappingStatus value)
{
    switch (value) {
    case MappingStatus::Mapped: return "MAPPED";
    case MappingStatus::Review: return "REVIEW";
    case MappingStatus::Unmapped: return "UNMAPPED";
    case MappingStatus::UnknownStatus: return "UNKNOWN";
    case MappingStatus::Conflict: return "CONFLICT";
    }
    return {};
}
