#pragma once
#include <QJsonObject>
#include <QProcess>
#include <QVector>
#include <QString>
#include <memory>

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

// Долгоживущий процесс чтения метаданных PTB-XL: CSV индексируются и хешируются
// один раз на датасет, а не заново для каждой записи и каждого SCP-кода.
class PtbxlSession
{
public:
    explicit PtbxlSession(QString csvScript);
    ~PtbxlSession();
    PtbxlSession(const PtbxlSession&) = delete;
    PtbxlSession& operator=(const PtbxlSession&) = delete;

    bool open(const QString& datasetRoot, QString* error);
    bool isOpenFor(const QString& datasetRoot) const;
    bool row(int ecgId, PtbxlMetadata* out, QString* error);
    bool rows(const QVector<int>& ids, QVector<PtbxlMetadata>* out, QString* error);
    bool validate(QJsonObject* out, QString* error);
    bool manifest(const QString& signalPath, QJsonObject* out, QString* error);
    bool sourceManifest(const QString& hrPath, const QString& lrPath,
                        QJsonObject* out, QString* error);

private:
    bool request(const QJsonObject& req, QJsonObject* out, QString* error);
    static PtbxlMetadata parseRow(const QJsonObject& o);
    void close();

    QString m_csvScript;
    QString m_root;
    QProcess m_process;
    QByteArray m_buffer;
};
