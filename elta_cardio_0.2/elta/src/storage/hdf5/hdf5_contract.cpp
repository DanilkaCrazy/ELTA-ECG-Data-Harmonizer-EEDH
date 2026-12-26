#include "storage/hdf5/hdf5_contract.h"
#include "adapters/wfdb/wfdb_adapter.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QTemporaryDir>
#include <QDataStream>
#include <QFile>
#include <QLockFile>
#include <QUuid>

QJsonObject Hdf5Descriptor::toJson() const
{
    QJsonObject root;
    root["record_key"] = recordKey;
    root["storage_uri"] = storageUri;
    root["data_path"] = dataPath;
    root["start_time"] = startTime.isEmpty() ? QJsonValue::Null : QJsonValue(startTime);
    root["allow_non_finite"] = allowNonFinite;
    root["channel_count"] = channelCount;
    root["sample_count"] = sampleCount;
    QJsonObject time;
    if (nativeFs.has_value()) time["sampling_rate_hz"] = *nativeFs;
    else time["sampling_rate_hz"] = QJsonValue::Null;
    time["axis_order"] = axisOrder;
    root["time"] = time;
    QJsonObject signal;
    signal["sample_representation"] = toDbString(sampleRepresentation);
    root["signal"] = signal;
    QJsonObject channels;
    channels["lead_names"] = QJsonArray::fromStringList(leadNames);
    channels["units"] = QJsonArray::fromStringList(units);
    QJsonArray g, z, a;
    for (double v : gains) g << v;
    for (double v : adcZero) z << v;
    for (bool v : availability) a << v;
    channels["gain"] = g;
    channels["adc_zero"] = z;
    channels["availability"] = a;
    root["channels"] = channels;
    QJsonObject prov;
    prov["source_dataset"] = sourceDataset;
    prov["adapter_version"] = adapterVersion;
    prov["representation"] = representation;
    prov["processing_history"] = processingHistory;
    root["provenance"] = prov;
    return root;
}

bool writeSignalToHdf5(const EcgIrRecord& ir, const SignalBlock& block,
                       const QString& h5Path, QString* error)
{
    if (ir.signalList.empty()) { if (error) *error = "ECG-IR не содержит сигнала"; return false; }
    const auto& sig = ir.signalList.front();
    const qint64 channels = sig.channelCount;
    if (channels <= 0 || sig.sampleCount <= 0 || block.values.size() != channels * sig.sampleCount) {
        if (error) *error = "Несовпадение формы блока отсчётов и ECG-IR";
        return false;
    }
    QTemporaryDir dir;
    if (!dir.isValid()) { if (error) *error = "Нет временного каталога"; return false; }
    const QString raw = dir.path() + "/signal.bin";
    QFile rf(raw);
    if (!rf.open(QIODevice::WriteOnly)) { if (error) *error = "Не удалось записать блок отсчётов"; return false; }
    QDataStream ds(&rf);
    ds.setByteOrder(QDataStream::LittleEndian);
    ds.setFloatingPointPrecision(QDataStream::SinglePrecision);
    for (float v : block.values) ds << v;
    rf.close();

    Hdf5Descriptor d;
    d.recordKey = ir.ref.sourceRecordKey;
    d.storageUri = h5Path;
    d.dataPath = raw;
    d.channelCount = int(channels);
    d.sampleCount = sig.sampleCount;
    d.nativeFs = sig.nativeFs;
    d.sourceDataset = ir.ref.datasetId.toString(QUuid::WithoutBraces);
    d.adapterVersion = ir.ref.adapterVersion;
    for (const auto& ch : ir.channels) {
        d.leadNames << ch.canonicalLead;
        d.units << ch.unit;
        d.gains << ch.gain.value_or(0.0);
        d.adcZero << ch.adcZero.value_or(0.0);
        d.availability << ch.available;
    }
    const QString descriptor = dir.path() + "/hdf5.json";
    QFile dj(descriptor);
    if (!dj.open(QIODevice::WriteOnly)) { if (error) *error = "Не удалось записать дескриптор HDF5"; return false; }
    dj.write(QJsonDocument(d.toJson()).toJson());
    dj.close();

    QProcess writer;
    writer.start("python", {QStringLiteral(ELTA_HDF5_WRITER_SCRIPT), descriptor, h5Path});
    if (!writer.waitForFinished(60000)) {
        writer.kill(); writer.waitForFinished(1000);
        if (error) *error = "Таймаут записи HDF5";
        return false;
    }
    if (writer.exitCode() != 0) {
        if (error) *error = QString::fromUtf8(writer.readAllStandardError()).trimmed();
        return false;
    }
    return true;
}

bool verifyHdf5File(const QString& h5Path, int channelCount, qint64 sampleCount,
                    const std::optional<double>& nativeFs, QString* error,
                    QString* contentSha256, const QString& expectedContentSha256)
{
    if (!QFile::exists(h5Path)) {
        if (error) *error = "HDF5-файл отсутствует: " + h5Path;
        return false;
    }
    QStringList args{QStringLiteral(ELTA_HDF5_VERIFY_SCRIPT), h5Path,
                     QString::number(channelCount), QString::number(sampleCount),
                     nativeFs.has_value() ? QString::number(*nativeFs, 'g', 17) : "nan"};
    if (!expectedContentSha256.isEmpty()) args << expectedContentSha256;
    QProcess verifier;
    verifier.start("python", args);
    if (!verifier.waitForFinished(60000)) {
        verifier.kill(); verifier.waitForFinished(1000);
        if (error) *error = "Таймаут проверки HDF5";
        return false;
    }
    if (verifier.exitCode() != 0) {
        if (error) *error = QString::fromUtf8(verifier.readAllStandardError()).trimmed();
        return false;
    }
    const QJsonObject o = QJsonDocument::fromJson(verifier.readAllStandardOutput()).object();
    if (contentSha256) *contentSha256 = o.value("content_sha256").toString();
    return true;
}

bool publishHdf5Atomically(const EcgIrRecord& ir, const SignalBlock& block,
                           const QString& finalPath, bool* publishedNow,
                           QString* error, QString* contentSha256)
{
    if (publishedNow) *publishedNow = false;
    if (ir.signalList.empty()) { if (error) *error = "ECG-IR не содержит сигнала"; return false; }
    // Блокировка публикации по конечному пути защищает от конкурентной записи
    // двумя экземплярами приложения.
    QLockFile lock(finalPath + ".lock");
    lock.setStaleLockTime(30000);
    if (!lock.tryLock(10000)) {
        if (error) *error = "Файл HDF5 заблокирован другим процессом: " + finalPath;
        return false;
    }
    const auto& sig = ir.signalList.front();
    // Уникальное временное имя исключает конфликт при аварийном завершении.
    const QString tmp = finalPath + ".tmp." +
                        QUuid::createUuid().toString(QUuid::WithoutBraces) + ".h5";
    if (!writeSignalToHdf5(ir, block, tmp, error)) {
        QFile::remove(tmp);
        return false;
    }
    QString expectedDigest;
    if (!verifyHdf5File(tmp, sig.channelCount, sig.sampleCount, sig.nativeFs,
                        error, &expectedDigest)) {
        QFile::remove(tmp);
        return false;
    }
    // Существующий файл принимается только при совпадении структуры И содержимого.
    if (QFile::exists(finalPath)) {
        QString existingDigest;
        if (verifyHdf5File(finalPath, sig.channelCount, sig.sampleCount, sig.nativeFs,
                           nullptr, &existingDigest, expectedDigest)) {
            QFile::remove(tmp);
            if (contentSha256) *contentSha256 = expectedDigest;
            return true;
        }
        QFile::remove(finalPath);
    }
    if (!QFile::rename(tmp, finalPath)) {
        if (error) *error = "Не удалось атомарно опубликовать HDF5: " + finalPath;
        QFile::remove(tmp);
        return false;
    }
    if (contentSha256) *contentSha256 = expectedDigest;
    if (publishedNow) *publishedNow = true;
    return true;
}
