#include "adapters/storage/hdf5_signal_storage.h"
#include <QProcess>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QDataStream>

Hdf5SignalStorage::Hdf5SignalStorage(QString catalogScript)
    : m_catalogScript(std::move(catalogScript)) {}

bool Hdf5SignalStorage::readBlock(const SignalReadRequest& request,
                                  SignalReadResult* result, QString* error)
{
    if (!result) { if (error) *error = "Результат чтения обязателен"; return false; }
    *result = {};
    QTemporaryDir dir;
    const QString meta = dir.path() + "/block.json";
    const QString raw = dir.path() + "/block.bin";
    QProcess process;
    process.start("python", {m_catalogScript, "block", request.sourceKey,
                             QString::number(request.startSample),
                             QString::number(request.sampleCount),
                             request.channels.join(","), meta, raw});
    if (!process.waitForFinished(60000)) {
        process.kill(); process.waitForFinished(1000);
        if (error) *error = "Таймаут оконного чтения HDF5";
        return false;
    }
    if (process.exitCode() != 0) {
        if (error) *error = QString::fromUtf8(process.readAllStandardError()).trimmed();
        return false;
    }
    QFile mf(meta);
    if (!mf.open(QIODevice::ReadOnly)) { if (error) *error = "Метаданные блока недоступны"; return false; }
    const QJsonObject o = QJsonDocument::fromJson(mf.readAll()).object();
    const int channels = o.value("shape").toArray()[0].toInt();
    const qint64 samples = o.value("shape").toArray()[1].toVariant().toLongLong();
    result->samplingRateHz = o.value("samplingRateHz").toDouble();
    result->totalSamples = o.value("totalSamples").toVariant().toLongLong();
    result->actualStartSample = o.value("actualStartSample").toVariant().toLongLong();
    for (const auto& v : o.value("channelNames").toArray()) result->channelNames << v.toString();

    QFile rf(raw);
    if (!rf.open(QIODevice::ReadOnly)) { if (error) *error = "Блок отсчётов недоступен"; return false; }
    QDataStream ds(&rf);
    ds.setByteOrder(QDataStream::LittleEndian);
    ds.setFloatingPointPrecision(QDataStream::SinglePrecision);
    result->samples.resize(channels);
    for (int c = 0; c < channels; ++c) {
        result->samples[c].resize(int(samples));
        for (qint64 i = 0; i < samples; ++i) {
            float v = 0.0f;
            ds >> v;
            result->samples[c][int(i)] = v;
        }
    }
    return true;
}
