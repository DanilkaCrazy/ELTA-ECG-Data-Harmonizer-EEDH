#pragma once
#include "core/domain/ecg_ir.h"
#include "core/application/IECGDatasetAdapter.h"

struct WfdbMetadata {
    QString recordName;
    double fs = 0.0;
    int channels = 0;
    qint64 samples = 0;
    QStringList leads;
    QStringList units;
    QVector<double> gains;
    QVector<double> adcZero;
    QVector<double> baseline;
    QStringList formats;
    QStringList comments;
};

struct SignalBlock {
    QVector<float> values; // [channel][sample]
    int channels = 0;
    qint64 start = 0;
    qint64 count = 0;
};

struct WfdbAnnotationItem {
    std::optional<qint64> sample; // абсолютная координата; nullopt для RECORD-меток
    QString symbol;
    QString auxNote;
    QString level;
    int ordinal = 0;
    QString sourceFile;
    QString sourceSystem;
    QString method;
};

// Thin C++ wrapper over the official `wfdb` Python library.
// Metadata, signal blocks and annotations are read separately so long records
// never have to be loaded into memory in one piece.
class WfdbAdapter
{
public:
    explicit WfdbAdapter(QString scriptPath = QStringLiteral(ELTA_WFDB_ADAPTER_SCRIPT));

    bool inspect(const QString& recordPath, WfdbMetadata* out, QString* error) const;
    bool readSignalBlock(const QString& recordPath, qint64 start, qint64 count,
                         SignalBlock* out, QString* error) const;
    bool readAnnotations(const QString& recordPath, qint64 start, qint64 end,
                         QVector<WfdbAnnotationItem>* out, QString* error) const;
    EcgIrRecord readRecord(const QString& recordPath, qint64 start, qint64 end, QString* error,
                           const QString& datasetName = QStringLiteral("MIT-BIH Arrhythmia")) const;

    static QString adapterVersion() { return "wfdb-python-5.0.0-elta-1.0.0"; }
private:
    QString m_script;
};
