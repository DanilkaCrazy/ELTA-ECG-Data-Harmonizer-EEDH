#pragma once
#include "core/domain/ecg_ir.h"
#include <QJsonObject>

struct Hdf5Descriptor {
    QString recordKey;
    QString storageUri;
    QString dataPath;
    QString startTime;
    bool allowNonFinite = false;
    int channelCount = 0;
    qint64 sampleCount = 0;
    std::optional<double> nativeFs;
    SampleRepresentation sampleRepresentation = SampleRepresentation::PhysicalFloat32;
    QString axisOrder = "channel,sample";
    QStringList leadNames;
    QStringList units;
    QVector<double> gains;
    QVector<double> adcZero;
    QVector<bool> availability;
    QString sourceDataset;
    QString adapterVersion;
    QString representation;
    QString processingHistory = "[]";
    QJsonObject toJson() const;
};

struct SignalBlock;

// Записывает реальный блок float32 [channels, samples] в HDF5 по контракту.
bool writeSignalToHdf5(const EcgIrRecord& ir, const SignalBlock& block,
                       const QString& h5Path, QString* error = nullptr);

// Проверка целостности существующего HDF5 (форма, dtype, fs, конечность отсчётов).
bool verifyHdf5File(const QString& h5Path, int channelCount, qint64 sampleCount,
                    const std::optional<double>& nativeFs, QString* error = nullptr,
                    QString* contentSha256 = nullptr,
                    const QString& expectedContentSha256 = QString());

// Атомарная публикация: tmp -> verify -> rename. Возвращает true, если файл
// был создан/перезаписан (false — существующий-file прошёл проверку).
bool publishHdf5Atomically(const EcgIrRecord& ir, const SignalBlock& block,
                           const QString& finalPath, bool* publishedNow,
                           QString* error = nullptr, QString* contentSha256 = nullptr);
