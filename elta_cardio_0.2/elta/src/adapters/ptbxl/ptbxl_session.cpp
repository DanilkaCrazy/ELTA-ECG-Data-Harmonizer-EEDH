#include "adapters/ptbxl/ptbxl_session.h"
#include <QJsonDocument>
#include <QJsonArray>

PtbxlSession::PtbxlSession(QString csvScript) : m_csvScript(std::move(csvScript)) {}

PtbxlSession::~PtbxlSession()
{
    close();
}

void PtbxlSession::close()
{
    if (m_process.state() != QProcess::NotRunning) {
        m_process.write("{\"cmd\":\"quit\"}\n");
        m_process.waitForBytesWritten(1000);
        m_process.waitForFinished(2000);
        if (m_process.state() != QProcess::NotRunning) {
            m_process.kill();
            m_process.waitForFinished(1000);
        }
    }
    m_root.clear();
    m_buffer.clear();
}

bool PtbxlSession::open(const QString& datasetRoot, QString* error)
{
    if (isOpenFor(datasetRoot)) return true;
    close();
    m_process.start("python", {m_csvScript, "serve",
                               datasetRoot + "/ptbxl_database.csv",
                               datasetRoot + "/scp_statements.csv"});
    if (!m_process.waitForStarted(10000)) {
        if (error) *error = "PTB-XL metadata session failed to start: " + m_process.errorString();
        return false;
    }
    m_root = datasetRoot;
    QJsonObject stats;
    if (!validate(&stats, error)) {
        close();
        return false;
    }
    return true;
}

bool PtbxlSession::isOpenFor(const QString& datasetRoot) const
{
    return m_root == datasetRoot && m_process.state() == QProcess::Running;
}

bool PtbxlSession::request(const QJsonObject& req, QJsonObject* out, QString* error)
{
    if (m_process.state() != QProcess::Running) {
        if (error) *error = "PTB-XL metadata session is not running";
        return false;
    }
    m_process.write(QJsonDocument(req).toJson(QJsonDocument::Compact) + "\n");
    if (!m_process.waitForBytesWritten(10000)) {
        if (error) *error = "PTB-XL metadata session write failed";
        return false;
    }
    int idx = m_buffer.indexOf('\n');
    while (idx < 0) {
        if (!m_process.waitForReadyRead(60000)) {
            if (error) *error = "PTB-XL metadata session timeout (exit=" +
                                QString::number(m_process.exitCode()) + "): " +
                                QString::fromUtf8(m_process.readAllStandardError()).left(300);
            return false;
        }
        m_buffer += m_process.readAllStandardOutput();
        idx = m_buffer.indexOf('\n');
    }
    const QByteArray line = m_buffer.left(idx);
    m_buffer.remove(0, idx + 1);
    const QJsonObject resp = QJsonDocument::fromJson(line).object();
    if (resp.contains("error")) {
        if (error) *error = resp.value("error").toString();
        return false;
    }
    *out = resp;
    return true;
}

PtbxlMetadata PtbxlSession::parseRow(const QJsonObject& o)
{
    PtbxlMetadata out;
    out.ecgId = o.value("ecg_id").toInt();
    out.patientId = o.value("patient_id").toInt();
    out.fold = o.value("strat_fold").toInt();
    out.age = o.value("age").toString();
    out.sex = o.value("sex").toString();
    out.filenameHr = o.value("filename_hr").toString();
    out.filenameLr = o.value("filename_lr").toString();
    for (const auto& v : o.value("scp_codes").toArray()) {
        const QJsonObject c = v.toObject();
        PtbxlCode code;
        code.code = c.value("code").toString();
        code.value = c.value("value").toDouble();
        code.diagnosticClass = c.value("diagnostic_class").toString();
        code.diagnosticSubclass = c.value("diagnostic_subclass").toString();
        code.statementCategory = c.value("statement_category").toString();
        code.description = c.value("description").toString();
        out.codes.push_back(code);
    }
    return out;
}

bool PtbxlSession::row(int ecgId, PtbxlMetadata* out, QString* error)
{
    QJsonObject resp;
    if (!request(QJsonObject{{"cmd", "row"}, {"ecg_id", ecgId}}, &resp, error)) return false;
    *out = parseRow(resp);
    return true;
}

bool PtbxlSession::rows(const QVector<int>& ids, QVector<PtbxlMetadata>* out, QString* error)
{
    QJsonArray arr;
    for (int id : ids) arr << id;
    QJsonObject resp;
    if (!request(QJsonObject{{"cmd", "rows"}, {"ecg_ids", arr}}, &resp, error)) return false;
    for (const auto& v : resp.value("rows").toArray())
        out->push_back(parseRow(v.toObject()));
    return true;
}

bool PtbxlSession::validate(QJsonObject* out, QString* error)
{
    return request(QJsonObject{{"cmd", "validate"}}, out, error);
}

bool PtbxlSession::manifest(const QString& signalPath, QJsonObject* out, QString* error)
{
    return request(QJsonObject{{"cmd", "manifest"}, {"signal_path", signalPath}}, out, error);
}

bool PtbxlSession::sourceManifest(const QString& hrPath, const QString& lrPath,
                                  QJsonObject* out, QString* error)
{
    return request(QJsonObject{{"cmd", "source_manifest"},
                               {"hr_path", hrPath}, {"lr_path", lrPath}}, out, error);
}
