#pragma once
#include "core/domain/ecg_ir.h"
#include "adapters/wfdb/wfdb_adapter.h"

struct PtbxlCode {
    QString code;
    double value = 0.0;
    QString diagnosticClass;
    QString diagnosticSubclass;
    QString statementCategory;
    QString description;
};

struct PtbxlMetadata {
    int ecgId = 0;
    int patientId = 0;
    int fold = 0;
    QString age, sex;
    QString filenameHr, filenameLr;
    QVector<PtbxlCode> codes;
};

class PtbxlAdapter
{
public:
    explicit PtbxlAdapter(QString csvScript = QStringLiteral(ELTA_PTBXL_CSV_SCRIPT));

    bool readMetadata(const QString& datasetRoot, int ecgId, PtbxlMetadata* out, QString* error) const;
    bool validateDatabase(const QString& datasetRoot, QJsonObject* out, QString* error) const;
    EcgIrRecord buildRecord(const QString& datasetRoot, int ecgId, const QString& variant,
                            qint64 start, qint64 count, QString* error) const;

    static QString adapterVersion() { return "PTBXLAdapter-1.0.3"; }
    static QString datasetName() { return "PTB-XL"; }
    static QString datasetVersion() { return "1.0.3"; }
private:
    QString m_csvScript;
    WfdbAdapter m_wfdb;
};
