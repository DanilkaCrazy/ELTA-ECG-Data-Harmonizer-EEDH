#pragma once
#include "core/domain/ecg_ir.h"
#include "adapters/wfdb/wfdb_adapter.h"
#include "adapters/ptbxl/ptbxl_session.h"
#include <memory>

class PtbxlAdapter
{
public:
    explicit PtbxlAdapter(QString csvScript = QStringLiteral(ELTA_PTBXL_CSV_SCRIPT));

    bool readMetadata(const QString& datasetRoot, int ecgId, PtbxlMetadata* out, QString* error) const;
    bool readMetadataBatch(const QString& datasetRoot, const QVector<int>& ids,
                           QVector<PtbxlMetadata>* out, QString* error) const;
    bool validateDatabase(const QString& datasetRoot, QJsonObject* out, QString* error) const;
    EcgIrRecord buildRecord(const QString& datasetRoot, int ecgId, const QString& variant,
                            qint64 start, qint64 count, QString* error) const;
    bool buildRecords(const QString& datasetRoot, const QVector<int>& ids, const QString& variant,
                      qint64 start, qint64 count, QVector<EcgIrRecord>* out, QString* error) const;

    static QString adapterVersion() { return "PTBXLAdapter-1.0.3"; }
    static QString datasetName() { return "PTB-XL"; }
    static QString datasetVersion() { return "1.0.3"; }
private:
    EcgIrRecord buildFromMetadata(const QString& datasetRoot, const PtbxlMetadata& meta,
                                  const QString& variant, qint64 start, qint64 count,
                                  QString* error) const;
    bool ensureSession(const QString& datasetRoot, QString* error) const;

    QString m_csvScript;
    WfdbAdapter m_wfdb;
    mutable std::unique_ptr<PtbxlSession> m_session;
};
