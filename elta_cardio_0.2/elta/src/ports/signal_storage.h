#pragma once
#include <QtCore>

struct SignalReadRequest {
    QString sourceKey;
    qint64 startSample = 0;
    qint64 sampleCount = 0;     // 0 = до конца записи
    QStringList channels;       // пусто = все отведения
};

struct SignalReadResult {
    QVector<QVector<float>> samples; // [channels][samples]
    double samplingRateHz = 0.0;
    qint64 totalSamples = 0;
    qint64 actualStartSample = 0;
    QStringList channelNames;
};

// Оконное чтение сигнала: рабочая станция запрашивает только видимый
// диапазон отсчётов и нужные отведения, не загружая всю запись в память.
class ISignalStorage {
public:
    virtual ~ISignalStorage() = default;
    virtual bool readBlock(const SignalReadRequest& request,
                           SignalReadResult* result, QString* error) = 0;
};
