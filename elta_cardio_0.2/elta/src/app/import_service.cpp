#include "app/import_service.h"
#include "adapters/ptbxl/ptbxl_adapter.h"
#include "adapters/wfdb/wfdb_adapter.h"
#include "adapters/postgres/elta_persistence.h"
#include "storage/hdf5/hdf5_contract.h"
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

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
    bool publishedNow = false;
    if (!publishHdf5Atomically(ir, block, uri, &publishedNow, &error)) {
        ++out->failed;
        *errors << ir.ref.sourceRecordKey + ": " + error;
        return false;
    }
    EltaPersistence persistence;
    PersistenceOptions options;
    options.datasetName = request.datasetName;
    options.datasetVersion = request.datasetVersion;
    if (ir.membership.has_value()) options.subjectKey = ir.membership->subjectKey;
    if (!persistence.importRecord(ir, options, uri, &error)) {
        // Откат только что опубликованного файла; ранее существующий не трогаем.
        if (publishedNow) QFile::remove(uri);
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
    if (out) *out = {};
    m_cancel.store(false);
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
            if (m_cancel.load()) { if (out) out->cancelled = true; break; }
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
                if (out) out->cancelled = true;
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
                if (out) out->cancelled = true;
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
    if (out) out->errors = errors;
    if (out && out->cancelled) {
        if (error) *error = "Импорт отменён пользователем";
        return false;
    }
    if (error) *error = errors.join("\n");
    return out && out->failed == 0;
}
