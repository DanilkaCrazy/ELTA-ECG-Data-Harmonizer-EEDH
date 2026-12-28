#pragma once
#include <QObject>
#include <QVariantMap>
#include "ports/ports.h"
#include "ports/signal_storage.h"

struct DerivedRequest {
    QString sourceKey;
    QString operation = "RESAMPLE";
    double targetFs = 250.0;
    bool antiAlias = true;
    QStringList channels;   // пусто = все отведения
    QVariantMap parameters;
};

struct DerivedOutcome {
    QString derivedKey;
    QString signalId;
    QString runId;
    QString storageUri;
    int channelCount = 0;
    qint64 sampleCount = 0;
    double fs = 0.0;
    QString contentSha256;
};

// Создаёт производный сигнал: автономный HDF5 + ecg_signal(origin=DERIVED)
// + ecg_processing_run + provenance в одной транзакции PostgreSQL.
class DerivedSignalService : public QObject
{
    Q_OBJECT
public:
    explicit DerivedSignalService(ISignalStorage* storage, QObject* parent = nullptr);
    bool createDerived(const DerivedRequest& request, DerivedOutcome* out, QString* error);

    static QString algorithmVersion() { return "ELTAResampler-FIR-Hann-1.0.0"; }
    static QString adapterVersion() { return "ELTAProcessing-1.0.0"; }

private:
    ISignalStorage* m_storage;
};
