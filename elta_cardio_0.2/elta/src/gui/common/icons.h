#pragma once
#include <QtGui>
#include <QtCore>

namespace ico {
enum class Kind { Home, Projects, Library, Station, Processing, Labels, Qc, Experiments, Export, Profiles,
                  Add, Save, Play, Stop, Scan, Import, Theme, Language, Delete, Folder, Check };

inline QIcon make(Kind kind, const QColor& color = QColor("#087FC4"), int size = 24)
{
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r(2, 2, size - 4, size - 4);
    p.setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    switch (kind) {
    case Kind::Home:
        p.drawLine(QPointF(4, size / 2.0), QPointF(r.center().x(), 4));
        p.drawLine(QPointF(r.center().x(), 4), QPointF(size - 4, size / 2.0));
        p.drawRect(QRectF(6, size / 2.0, size - 12, size / 2.0 - 4));
        break;
    case Kind::Projects:
        p.drawRect(QRectF(4, 6, size - 8, size - 11));
        p.drawLine(4, 11, size - 4, 11);
        break;
    case Kind::Library:
        p.drawRect(QRectF(4, 7, size - 8, size - 11));
        p.drawLine(4, 7, 4, 12);
        break;
    case Kind::Station:
        p.drawLine(3, size / 2.0, size - 3, size / 2.0);
        for (int i = 0; i < 3; ++i) {
            const double cx = 6 + i * (size - 12) / 2.0;
            p.drawLine(cx, 6, cx - 2, size / 2.0);
            p.drawLine(cx - 2, size / 2.0, cx + 2, size / 2.0 + 3);
            p.drawLine(cx + 2, size / 2.0 + 3, cx + 4, size / 2.0 - 2);
        }
        break;
    case Kind::Processing:
        for (int i = 0; i < 3; ++i) {
            const double y = 7 + i * (size - 14) / 2.0;
            p.drawLine(4, y, size - 4, y);
            p.setBrush(color);
            p.drawEllipse(QPointF(7 + i * 3, y), 2, 2);
            p.setBrush(Qt::NoBrush);
        }
        break;
    case Kind::Labels:
        p.drawRect(QRectF(4, 6, size - 8, size - 12));
        p.drawLine(8, size / 2.0, size - 8, size / 2.0);
        break;
    case Kind::Qc:
        p.drawRect(QRectF(size / 2.0 - 8, 4, 16, size - 9));
        p.drawLine(size / 2.0, 9, size / 2.0, size - 7);
        p.drawLine(size / 2.0 - 4, size / 2.0, size / 2.0 - 1, size / 2.0 + 3);
        p.drawLine(size / 2.0 - 1, size / 2.0 + 3, size / 2.0 + 5, size / 2.0 - 4);
        break;
    case Kind::Experiments:
        p.drawLine(4, size - 5, 4, 6);
        p.drawLine(4, size - 5, size - 4, size - 5);
        p.drawRect(QRectF(8, size - 14, 4, 9));
        p.drawRect(QRectF(15, size - 19, 4, 14));
        break;
    case Kind::Export:
        p.drawLine(size / 2.0, 4, size / 2.0, size - 8);
        p.drawLine(size / 2.0, size - 8, size / 2.0 - 5, size - 13);
        p.drawLine(size / 2.0, size - 8, size / 2.0 + 5, size - 13);
        p.drawLine(5, size - 4, size - 5, size - 4);
        break;
    case Kind::Profiles:
        p.drawEllipse(QPointF(size / 2.0, 8), 4, 4);
        p.drawArc(QRectF(5, 14, size - 10, size - 17), 0, 2880);
        break;
    case Kind::Add:
        p.drawLine(size / 2.0, 5, size / 2.0, size - 5);
        p.drawLine(5, size / 2.0, size - 5, size / 2.0);
        break;
    case Kind::Save:
        p.drawRect(QRectF(4, 5, size - 8, size - 10));
        p.drawLine(8, 5, 8, 11);
        p.drawLine(size - 8, 5, size - 8, 11);
        p.drawRect(QRectF(8, 13, size - 16, size - 18));
        break;
    case Kind::Play: {
        p.setBrush(color);
        QPolygonF tri; tri << QPointF(7, 5) << QPointF(size - 6, size / 2.0) << QPointF(7, size - 5);
        p.drawPolygon(tri);
        break;
    }
    case Kind::Stop:
        p.setBrush(color);
        p.drawRect(QRectF(6, 6, size - 12, size - 12));
        break;
    case Kind::Scan:
        p.drawRect(QRectF(4, 7, 6, 5));
        p.drawRect(QRectF(size - 10, 7, 6, 5));
        p.drawLine(size / 2.0, 4, size / 2.0, size - 4);
        break;
    case Kind::Import:
        p.drawLine(size / 2.0, 4, size / 2.0, size - 10);
        p.drawLine(size / 2.0, size - 10, size / 2.0 - 5, size - 15);
        p.drawLine(size / 2.0, size - 10, size / 2.0 + 5, size - 15);
        break;
    case Kind::Theme:
        p.setBrush(color);
        p.drawChord(QRectF(4, 4, size - 8, size - 8), 90 * 16, 180 * 16);
        p.setBrush(Qt::NoBrush);
        break;
    case Kind::Language:
        p.drawEllipse(QRectF(4, 4, size - 8, size - 8));
        p.drawLine(4, size / 2.0, size - 4, size / 2.0);
        p.drawArc(QRectF(size / 2.0 - 6, 4, 12, size - 8), 90 * 16, 180 * 16);
        break;
    case Kind::Delete:
        p.drawLine(6, 8, size - 6, 8);
        p.drawLine(size / 2.0, 5, size / 2.0, 8);
        p.drawRect(QRectF(8, 11, size - 16, size - 15));
        p.drawLine(10, 14, size - 10, size - 6);
        p.drawLine(size - 10, 14, 10, size - 6);
        break;
    case Kind::Folder:
        p.drawRect(QRectF(4, 8, size - 8, size - 12));
        p.drawLine(4, 8, 9, 5);
        p.drawLine(9, 5, size - 4, 5);
        break;
    case Kind::Check:
        p.drawLine(5, size / 2.0, 10, size - 7);
        p.drawLine(10, size - 7, size - 5, 6);
        break;
    }
    p.end();
    return QIcon(pix);
}
} // namespace ico
