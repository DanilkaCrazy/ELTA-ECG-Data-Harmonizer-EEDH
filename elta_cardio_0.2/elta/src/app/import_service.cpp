#include "app/import_service.h"
#include "adapters/ptbxl/ptbxl_adapter.h"
#include "adapters/wfdb/wfdb_adapter.h"
#include "adapters/postgres/elta_persistence.h"
#include "storage/hdf5/hdf5_contract.h"
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QUuid>

namespace {
QString safeKey(const QString& key)
{
    QString out;
    for (QChar c : key) out += (c.isLetterOrNumber() || c == '_' || c == '-') ? c : QChar('_');
    return out.left(80);
}

QString hdf5Root()
{
    const QString root = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/hdf5";
    QDir().mkpath(root);
    return root;
}

bool journal(const QStringList& args, QString* error = nullptr)
{
    QProcess p;
    p.start("python", QStringList{QStringLiteral(ELTA_IMPORT_JOURNAL_SCRIPT)} + args);
    if (!p.waitForFinished(15000)) {
        p.kill(); p.waitForFinished(1000);
        if (error) *error = "Таймаут журнала публикации";
        return false;
    }
    if (p.exitCode() != 0) {
        if (error) *error = QString::fromUtf8(p.readAllStandardError()).trimmed();
        return false;
    }
    return true;
}
}

ImportService::ImportService(QObject* parent) : QObject(parent) {}

bool ImportService::importOne(const EcgIrRecord& ir, const WfdbAdapter& wfdb,
                              const ImportRequest& request, const QString& root,
                              ImportOutcome* out, QStringList* errors)
{
    if (ir.signalList.empty()) {
        ++out->failed;
        *errors << "Пустой ECG-IR для записи " + ir.ref.sourceRecordKey;
        return false;
    }
    const auto& sig = ir.signalList.front();
    if (m_cancel.load()) {
        out->cancelled = true;
        return false;
    }
    SignalBlock block;
    QString error;
    if (!wfdb.readSignalBlock(ir.sourceSignalPath, request.start, sig.sampleCount, &block, &error)) {
        ++out->failed;
        *errors << ir.ref.sourceRecordKey + ": " + error;
        return false;
    }
    // URI детерминирован по fingerprint: повторный импорт не создаёт новый файл
    // и не конфликтует с ранее сохранённым URI в ecg_signal.
    const QString uri = root + "/" + safeKey(request.datasetName) + "/" +
                        safeKey(ir.ref.sourceRecordKey) + "_" +
                        QString::fromUtf8(sig.importFingerprint.toHex()).left(16) + ".h5";
    QDir().mkpath(QFileInfo(uri).absolutePath());
    const QString operationId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString fingerprintHex = QString::fromUtf8(sig.importFingerprint.toHex());
    journal({"stage", operationId, sig.sourceRecordId.toString(QUuid::WithoutBraces),
             ir.ref.sourceRecordKey, sig.representation.isEmpty() ? "native" : sig.representation,
             uri, fingerprintHex});
    if (m_cancel.load()) {
        journal({"failed", operationId, "отменено до публикации"});
        out->cancelled = true;
        return false;
    }
    bool publishedNow = false;
    QString contentDigest;
    if (!publishHdf5Atomically(ir, block, uri, &publishedNow, &error, &contentDigest)) {
        journal({"failed", operationId, error});
        ++out->failed;
        *errors << ir.ref.sourceRecordKey + ": " + error;
        return false;
    }
    journal({"verified", operationId, "", contentDigest});
    journal({"published", operationId});
    EltaPersistence persistence;
    PersistenceOptions options;
    options.datasetName = request.datasetName;
    options.datasetVersion = request.datasetVersion;
    if (ir.membership.has_value()) options.subjectKey = ir.membership->subjectKey;
    if (m_cancel.load()) {
        if (publishedNow) QFile::remove(uri);
        journal({"failed", operationId, "отменено до регистрации в PostgreSQL"});
        out->cancelled = true;
        return false;
    }
    // elta_persistence.py помечает операцию REGISTERED в той же транзакции,
    // что и вставку ecg_signal.
    if (!persistence.importRecord(ir, options, uri, &error, operationId)) {
        // Откат только что опубликованного файла; ранее существующий не трогаем.
        if (publishedNow) QFile::remove(uri);
        journal({"failed", operationId, error});
        ++out->failed;
        *errors << ir.ref.sourceRecordKey + ": " + error;
        return false;
    }
    ++out->imported;
    out->importedKeys << ir.ref.sourceRecordKey;
    return true;
}

bool ImportService::importBatch(const ImportRequest& request, ImportOutcome* out, QString* error)
{
    // Флаг отмены сбрасывается вызывающей стороной ДО запуска рабочего потока,
    // чтобы запрос отмены не терялся между стартом потока и входом в importBatch.
    if (!out) {
        if (error) *error = "Результат импорта (ImportOutcome) обязателен";
        return false;
    }
    *out = {};
    if (m_cancel.load()) {
        out->cancelled = true;
        if (error) *error = "Импорт отменён пользователем";
        return false;
    }
    if (request.datasetRoot.isEmpty() || !QDir(request.datasetRoot).exists()) {
        if (error) *error = "Корневая папка датасета не найдена";
        return false;
    }
    const QString root = hdf5Root();
    WfdbAdapter wfdb;
    QStringList errors;
    emit progress(0, 0, "Подготовка импорта");

    if (QFile::exists(request.datasetRoot + "/ptbxl_database.csv")) {
        if (request.ecgIds.isEmpty()) {
            if (error) *error = "Не выбрано ни одного ecg_id PTB-XL";
            return false;
        }
        PtbxlAdapter adapter;
        QVector<EcgIrRecord> records;
        QStringList variants = request.variants.isEmpty() ? QStringList{"hr"} : request.variants;
        for (const auto& variant : variants) {
            if (m_cancel.load()) { out->cancelled = true; break; }
            QVector<EcgIrRecord> part;
            QString msg;
            if (!adapter.buildRecords(request.datasetRoot, request.ecgIds, variant,
                                      request.start, request.count, &part, &msg)) {
                if (error) *error = msg;
                return false;
            }
            records << part;
        }
        const int total = records.size();
        for (int i = 0; i < total; ++i) {
            if (m_cancel.load()) {
                out->cancelled = true;
                break;
            }
            const int before = out->failed;
            importOne(records[i], wfdb, request, root, out, &errors);
            emit progress(i + 1, total, QString("Импорт %1 (%2): %3").arg(
                records[i].ref.sourceRecordKey, records[i].signalList[0].representation,
                out->failed == before ? "OK" : "ошибка"));
        }
    } else {
        if (request.wfdbRecords.isEmpty()) {
            if (error) *error = "Не выбрано ни одной WFDB-записи";
            return false;
        }
        const int total = request.wfdbRecords.size();
        for (int i = 0; i < total; ++i) {
            if (m_cancel.load()) {
                out->cancelled = true;
                break;
            }
            QString err;
            const auto ir = wfdb.readRecord(request.wfdbRecords[i], request.start,
                                            request.start + request.count, &err,
                                            request.datasetName);
            if (ir.signalList.empty()) {
                ++out->failed;
                errors << request.wfdbRecords[i] + ": " + err;
            } else {
                importOne(ir, wfdb, request, root, out, &errors);
            }
            emit progress(i + 1, total, QString("Импорт %1").arg(QFileInfo(request.wfdbRecords[i]).fileName()));
        }
    }
    out->errors = errors;
    if (out->cancelled) {
        if (error) *error = "Импорт отменён пользователем";
        return false;
    }
    if (error) *error = errors.join("\n");
    return out->failed == 0;
}
