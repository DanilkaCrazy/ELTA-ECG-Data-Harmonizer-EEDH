#pragma once
#include <QtCore>

enum class AnnotationCategory { Beat, Qrs, Rhythm, Waveform, SignalQuality, Diagnostic };

struct WfdbAnnotation {
    int sample = 0;
    QString type;
    AnnotationCategory category = AnnotationCategory::SignalQuality;
};

// Minimal WFDB annotation stream: 2 bytes per record, sample = ((b0 >> 4) << 8) | b1,
// type code = b0 & 0x0f. Codes below are the subset used by ELTA fixtures.
QVector<WfdbAnnotation> readWfdbAnnotations(const QString& path, QString* error = nullptr);
