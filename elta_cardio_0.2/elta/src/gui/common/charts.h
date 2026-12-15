#pragma once
#include <QtWidgets>
#include <algorithm>
#include <cmath>

class ChartBase : public QWidget
{
public:
    using QWidget::QWidget;
protected:
    void paintGrid(QPainter& p) {
        p.fillRect(rect(), QColor("#FFFFFF"));
        p.setPen(QPen(QColor("#DCE8ED"), 1));
        for (int x = 0; x <= width(); x += 40) p.drawLine(x, 0, x, height());
        for (int y = 0; y <= height(); y += 40) p.drawLine(0, y, width(), y);
    }
};

class LineChart : public ChartBase
{
public:
    void setSeries(const QVector<double>& values, const QString& title) { m_values = values; m_title = title; update(); }
    void setThreshold(double threshold) { m_threshold = threshold; update(); }
    QVector<double> series() const { return m_values; }
    double threshold() const { return m_threshold; }
    QString title() const { return m_title; }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this); paintGrid(p);
        if (m_values.isEmpty()) return;
        double lo = *std::min_element(m_values.cbegin(), m_values.cend());
        double hi = *std::max_element(m_values.cbegin(), m_values.cend());
        if (std::abs(hi - lo) < 1e-9) { hi += 1; lo -= 1; }
        auto y = [&](double v) { return height() - 20 - (v - lo) / (hi - lo) * (height() - 40); };
        if (std::isfinite(m_threshold)) {
            p.setPen(QPen(QColor("#E8A23A"), 1, Qt::DashLine));
            p.drawLine(0, int(y(m_threshold)), width(), int(y(m_threshold)));
        }
        p.setPen(QPen(QColor("#087FC4"), 2));
        QPolygonF poly;
        for (int i = 0; i < m_values.size(); ++i)
            poly << QPointF(double(i) / std::max<qsizetype>(1, m_values.size() - 1) * width(), y(m_values[i]));
        p.drawPolyline(poly);
    }
private:
    QVector<double> m_values;
    double m_threshold = qSNaN();
    QString m_title;
};

class BarChart : public ChartBase
{
public:
    void setValues(const QVector<double>& values, const QStringList& labels) { m_values = values; m_labels = labels; update(); }
    QVector<double> values() const { return m_values; }
    QStringList labels() const { return m_labels; }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this); paintGrid(p);
        if (m_values.isEmpty()) return;
        const double hi = *std::max_element(m_values.cbegin(), m_values.cend());
        const double bw = double(width()) / m_values.size();
        for (int i = 0; i < m_values.size(); ++i) {
            const double h = hi > 0 ? m_values[i] / hi * (height() - 40) : 0;
            p.fillRect(QRectF(i * bw + 2, height() - 20 - h, bw - 4, h), QColor("#00A6DF"));
        }
    }
private:
    QVector<double> m_values;
    QStringList m_labels;
};

class Histogram : public ChartBase
{
public:
    void setValues(const QVector<double>& values, int bins) { m_values = values; m_bins = std::max(1, bins); update(); }
    int binCount() const { return m_bins; }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this); paintGrid(p);
        if (m_values.isEmpty()) return;
        const double lo = *std::min_element(m_values.cbegin(), m_values.cend());
        const double hi = *std::max_element(m_values.cbegin(), m_values.cend());
        QVector<int> counts(m_bins, 0);
        for (double v : m_values) {
            int b = int((v - lo) / std::max(1e-9, hi - lo) * m_bins);
            counts[std::clamp(b, 0, m_bins - 1)]++;
        }
        const int cmax = *std::max_element(counts.cbegin(), counts.cend());
        const double bw = double(width()) / m_bins;
        for (int i = 0; i < m_bins; ++i) {
            const double h = cmax > 0 ? double(counts[i]) / cmax * (height() - 40) : 0;
            p.fillRect(QRectF(i * bw + 1, height() - 20 - h, bw - 2, h), QColor("#00C6CE"));
        }
    }
private:
    QVector<double> m_values;
    int m_bins = 10;
};

class HeatmapRow : public ChartBase
{
public:
    void setValues(const QVector<double>& values, const QStringList& labels) { m_values = values; m_labels = labels; update(); }
    QVector<double> values() const { return m_values; }
protected:
    void paintEvent(QPaintEvent*) override {
        if (m_values.isEmpty()) return;
        const double cw = double(width()) / m_values.size();
        for (int i = 0; i < m_values.size(); ++i) {
            QColor c = m_values[i] >= 2.0 ? QColor("#D95C64")
                     : m_values[i] >= 1.0 ? QColor("#E8A23A") : QColor("#28A879");
            p_fill(this, i, cw, c, m_labels.value(i));
        }
    }
private:
    void p_fill(QWidget* w, int i, double cw, const QColor& c, const QString& label) {
        QPainter p(w);
        p.fillRect(QRectF(i * cw + 1, 1, cw - 2, double(w->height()) - 2), c);
        p.setPen(QColor("#303B45"));
        p.drawText(QRectF(i * cw, 0, cw, double(w->height())), Qt::AlignCenter, label);
    }
    QVector<double> m_values;
    QStringList m_labels;
};
