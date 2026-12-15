#include "adapters/wfdb/annotation_reader.h"

QVector<WfdbAnnotation> readWfdbAnnotations(const QString& path, QString* error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = "Не удалось открыть файл аннотаций: " + path;
        return {};
    }
    QVector<WfdbAnnotation> out;
    const QByteArray bytes = f.readAll();
    for (qsizetype i = 0; i + 1 < bytes.size(); i += 2) {
        const auto b0 = static_cast<unsigned char>(bytes[i]);
        const auto b1 = static_cast<unsigned char>(bytes[i + 1]);
        WfdbAnnotation a;
        a.sample = ((b0 >> 4) << 8) | b1;
        const int code = b0 & 0x0f;
        switch (code) {
        case 1: a.type = "N"; a.category = AnnotationCategory::Beat; break;
        case 2: a.type = "V"; a.category = AnnotationCategory::Beat; break;
        case 3: a.type = "R"; a.category = AnnotationCategory::Qrs; break;
        case 14: a.type = "AFIB"; a.category = AnnotationCategory::Rhythm; break;
        case 15: a.type = "NOISE"; a.category = AnnotationCategory::SignalQuality; break;
        default: a.type = QString("CODE_%1").arg(code); a.category = AnnotationCategory::SignalQuality; break;
        }
        out << a;
    }
    if (bytes.size() % 2 != 0 && error)
        *error = "Нечётное число байтов в файле аннотаций: " + path;
    return out;
}
