#pragma once
#include "core/domain/ecg_ir.h"

struct AdapterError {
    QString code;
    QString message;
    QVariantMap details;
};

struct SourceAnnotation {
    QString sourceCode;
    QString sourceSystem;
    AnnotationLevel level = AnnotationLevel::Record;
    std::optional<qint64> sampleIndex;
    std::optional<double> timeS;
    QString lead;
};

class IECGDatasetAdapter
{
public:
    virtual ~IECGDatasetAdapter() = default;
    virtual bool canOpen(const QString& source) const = 0;
    virtual DatasetDescriptor inspect(const QString& source, QString* error) = 0;
    virtual EcgIrRecord readRecord(const SourceRecordRef& ref, QString* error) = 0;
    virtual QVector<SourceAnnotation> readAnnotations(const SourceRecordRef& ref, QString* error) = 0;
    virtual QString adapterVersion() const = 0;
};
