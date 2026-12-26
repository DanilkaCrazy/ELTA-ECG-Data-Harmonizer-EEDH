#pragma once
#include "ports/ports.h"

// Реальный репозиторий: метаданные из PostgreSQL (elta.*), массивы — из HDF5.
// demo_provider.h остаётся отдельным слоем и не смешивается с реальными данными.
class RealRecordRepository : public IRecordRepository
{
public:
    explicit RealRecordRepository(QString catalogScript = QStringLiteral(ELTA_WORKSPACE_CATALOG_SCRIPT));
    void setDatasetFilter(const QString& datasetName) { m_datasetFilter = datasetName; }
    QString datasetFilter() const { return m_datasetFilter; }

    QVector<EcgRecord> records() const override;
    QVector<RecordSummary> summaries() const override;
    bool fetchSummaries(QVector<RecordSummary>* out, QString* error,
                        int* missingHdf5 = nullptr) const;
    QVector<DatasetInfo> datasets() const override;
    bool loadSignal(const QString& key, EcgRecord* out, QString* error) const override;
    bool removeByKey(const QString& key) override;

    // Проверка доступности реального контура (PostgreSQL + psycopg/h5py).
    bool probe(QString* error) const;

private:
    QStringList catalogArgs(const QStringList& args) const;
    QString m_catalogScript;
    QString m_datasetFilter;
};
