#pragma once
#include <QtCore>
#include <cmath>

struct Channel {
    int index = 0;
    QString sourceName;
    QString canonicalLead;
    QString unit;
    double gain = qSNaN();
    double adcZero = 0.0;
    bool available = true;
};

// Axis order is always [channel][sample].
struct SignalBuffer {
    QVector<QVector<float>> channels;
    double nativeFs = 0.0;
};

struct EcgRecord {
    QUuid id = QUuid::createUuid();
    QString sourceKey;
    QString datasetId;
    QString sourcePath;
    SignalBuffer signal;
    QVector<Channel> channels;
    qint64 windowOffsetSamples = 0; // смещение окна блока в исходной записи
    qint64 totalSamples = 0;        // 0 = весь сигнал загружен
    double duration() const;
};

struct AttentionRegion {
    QString lead;
    QString recordKey;
    int sampleStart = 0;
    int sampleEnd = 0;
    double score = 0.0;
    QString label;
};

struct ClassScore {
    QString label;
    double probability = 0.0;
};

struct TimelineItem {
    double timeStart = 0.0;
    double timeEnd = 0.0;
    QString label;
    double probability = 0.0;
};

struct Prediction {
    QString modelId;
    QVector<ClassScore> classes;
    QVector<TimelineItem> timeline;
    QVector<AttentionRegion> attention;
    QVector<double> perLeadWeights;
    QVariantMap meta;
};

enum class LabelStatus { Positive, Negative, Unknown, Unmapped, ReviewRequired, Confirmed };

struct ReferenceLabel {
    QString sourceCode;
    QString sourceSystem;
    QString canonicalConcept;
    LabelStatus status = LabelStatus::Unknown;
};

struct QcResult {
    QString rule;
    QString status;
    QString value;
};

struct QcReport {
    QUuid recordId;
    QVector<QcResult> results;
    QString overallStatus;
};

struct MetricsResult {
    QString metric;
    double value = 0.0;
    QString scope;
};

struct AgreementResult {
    QString pair;
    double value = 0.0;
    QString method;
};

struct Experiment {
    QUuid id = QUuid::createUuid();
    QString name;
    QString modelId;
    QVector<QUuid> recordIds;
    QVariantMap parameters;
    QString version;
};

// Manifest entry for a locally added model.
struct ModelSpec {
    QString id;
    QString name;
    QString format;
    QString path;
    QString inputName;
    QVector<int> inputShape;
    QStringList outputNames;
    QStringList classLabels;
    QString version;
};

double calibrate(double digital, double gain, double adcZero);
