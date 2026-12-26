#pragma once
#include <QtCore>
#include <optional>
#include <vector>

enum class SourceRepresentation { NativeDigital, DigitizedFromImage, Synthetic };
enum class SampleRepresentation { RawDigitalInt16, PhysicalFloat32 };
enum class SignalOrigin { Source, Derived, Reconstructed };
enum class ChannelProvenance { Measured, Derived, Reconstructed };
enum class AnnotationLevel { Record, Rhythm, Beat, Waveform, Event, Quality };
enum class MappingStatus { Mapped, Review, Unmapped, UnknownStatus, Conflict };

// Единственный источник идентичности набора данных для fingerprint и PostgreSQL.
QUuid deterministicDatasetUuid(const QString& datasetName, const QString& datasetVersion = "1.0.0");

QByteArray makeImportFingerprint(const QUuid& datasetId, const QString& sourceRecordKey,
                                 const QString& adapterVersion, const QByteArray& sourceSha256);

QString toDbString(SourceRepresentation value);
QString toDbString(SampleRepresentation value);
QString toDbString(SignalOrigin value);
QString toDbString(ChannelProvenance value);
QString toDbString(AnnotationLevel value);
QString toDbString(MappingStatus value);

struct SourceRecordRef {
    QUuid datasetId;
    QString sourceRecordKey;
    QByteArray sourceSha256;
    QString adapterVersion;
};

struct DatasetDescriptor {
    QUuid datasetId = QUuid::createUuid();
    QString sourceName;
    QString datasetVersion;
    QString license;
    QString doi;
    QString sourceUrl;
    QString adapterId;
    QString adapterVersion;
    QString cdmProfile = "5.5";
};

struct EcgSignal {
    QUuid signalId = QUuid::createUuid();
    QUuid sourceRecordId;
    QString storageUri;
    QString storageFormat = "HDF5";
    int schemaVersion = 1;
    int channelCount = 0;
    qint64 sampleCount = 0;
    std::optional<double> nativeFs;
    QString representation;          // "hr" / "lr" / "native" / "derived"
    SampleRepresentation sampleRepresentation = SampleRepresentation::PhysicalFloat32;
    SignalOrigin origin = SignalOrigin::Source;
    QString axisOrder = "channel,sample";
    QByteArray importFingerprint;
    std::optional<qint64> omopProcedureOccurrenceId;
};

struct EcgChannel {
    QUuid channelId = QUuid::createUuid();
    QUuid signalId;
    int channelIndex = 0;
    QString sourceName;
    QString canonicalLead;
    QString unit;
    std::optional<double> gain;
    std::optional<double> adcZero;
    bool available = true;
    ChannelProvenance provenance = ChannelProvenance::Measured;
};

struct EcgAnnotation {
    QUuid annotationId = QUuid::createUuid();
    QUuid sourceRecordId;
    QUuid signalId;
    AnnotationLevel level = AnnotationLevel::Record;
    QString sourceCode;
    QString sourceSystem;
    std::optional<qint64> sampleIndex;  // координаты исходной записи
    std::optional<qint64> startSample;  // начало фрагмента, к которому относится сигнал
    std::optional<double> timeS;
    std::optional<double> durationS;
    QString lead;
    MappingStatus status = MappingStatus::Unmapped;
    std::optional<qint64> targetStandardConceptId;
    QString eltaCode;
    QString method;
    QString reviewer;
    QString sourceFile;
    QString auxNote;
    int ordinal = 0;
    std::optional<double> sourceValue;
    QJsonObject sourcePayload;
};

struct EcgProcessingRun {
    QUuid runId = QUuid::createUuid();
    QUuid inputSignalId;
    QUuid outputSignalId;
    QString operation;
    QVariantMap parameters;
    QString adapterVersion;
    QString algorithmVersion;
};

struct DatasetSplit {
    QUuid splitId = QUuid::createUuid();
    QUuid datasetId;
    QString name;
    QString version;
    QString source;
};

struct SplitMembership {
    QUuid splitId;
    QUuid sourceRecordId;
    QString subjectKey;
    int fold = 0;
    QString partition;
};

struct EcgIrRecord {
    SourceRecordRef ref;
    SourceRepresentation representation = SourceRepresentation::NativeDigital;
    std::vector<EcgSignal> signalList;
    std::vector<EcgChannel> channels;
    std::vector<EcgAnnotation> annotations;
    std::vector<EcgProcessingRun> processingRuns;
    QJsonObject sourceManifest;
    QString sourceSignalPath;   // путь к исходному сигналу (без расширения WFDB)
    QStringList comments;
    std::optional<DatasetSplit> split;
    std::optional<SplitMembership> membership;
};
