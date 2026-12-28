#pragma once
#include <QtWidgets>
#include "domain/types.h"
#include "ports/ports.h"
#include <algorithm>
#include <cmath>

class TrackView : public QWidget
{
public:
    QVector<EcgRecord> records;
    QVector<AttentionRegion> attention;
    QVector<double> verticalScales;
    QVector<int> leads;
    double start = 0.0, span = 5.0, cursor = 0.0, amp = 1.0;
    bool grid = true;
    bool showAllLeads = false;

    void setRecords(const QVector<EcgRecord>& r) {
        records = r;
        const int rows = (showAllLeads && r.size() == 1)
                             ? int(r[0].signal.channels.size()) : r.size();
        verticalScales.resize(std::max(1, rows), 1.0);
        leads.resize(r.size(), 0);
        update();
    }
    void setAttention(const QVector<AttentionRegion>& a) { attention = a; update(); }
    void setStart(double v) { start = std::max(0.0, v); update(); }
    void setSpan(double v) { span = std::max(0.25, v); update(); }
    void setLeads(const QVector<int>& values) { leads = values; update(); }
    void setShowAllLeads(bool on) {
        showAllLeads = on;
        verticalScales.clear();
        update();
    }

    double fsFor(const AttentionRegion& a) const {
        for (const auto& r : records) {
            if (!a.recordKey.isEmpty() && r.sourceKey == a.recordKey) return r.signal.nativeFs;
            if (a.recordKey.isEmpty())
                for (const auto& ch : r.channels)
                    if (ch.canonicalLead == a.lead) return r.signal.nativeFs;
        }
        return 0.0;
    }
    int visibleAttentionCount() const {
        int count = 0;
        for (const auto& a : attention) {
            const double fs = fsFor(a);
            if (fs <= 0.0) continue;
            if (a.sampleEnd / fs >= start && a.sampleStart / fs <= start + span) ++count;
        }
        return count;
    }
    double horizontalSpan() const { return span; }
    double verticalScale(int i) const { return verticalScales.value(i, 1.0); }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), QColor("#FFFFFF"));
        auto x = [&](double t) { return (t - start) / span * width(); };
        if (grid) {
            p.setPen(QPen(QColor("#DCE8ED")));
            for (double t = std::floor(start * 5) / 5; t < start + span; t += 0.2)
                p.drawLine(QPointF(x(t), 0), QPointF(x(t), height()));
        }
        const bool multiLead = showAllLeads && records.size() == 1;
        const int n = int(std::max<qsizetype>(1, multiLead
                                                  ? records[0].signal.channels.size()
                                                  : records.size()));
        const double rowH = double(height()) / n;
        if (multiLead && verticalScales.size() < n) verticalScales.resize(n, 1.0);
        for (int i = 0; i < records.size(); ++i) {
            const EcgRecord& r = records[i];
            const int firstLead = multiLead ? 0 : leads.value(i, 0);
            const int lastLead = multiLead ? std::min<int>(r.signal.channels.size(), n) : firstLead + 1;
            for (int leadIndex = firstLead; leadIndex < lastLead; ++leadIndex) {
                if (r.signal.channels.isEmpty() || leadIndex >= r.signal.channels.size()) continue;
                const auto& d = r.signal.channels[leadIndex];
                const int row = multiLead ? leadIndex : i;
                const double mid = rowH * (row + 0.5);
                const double scale = rowH / 4 * amp * verticalScale(row);
                const qint64 fs = qint64(std::max(1.0, r.signal.nativeFs));
                const qint64 firstGlobal = qint64(start * r.signal.nativeFs);
                const qint64 lastGlobal = qint64((start + span) * r.signal.nativeFs) + 1;
                const qint64 first = std::max<qint64>(0, firstGlobal - r.windowOffsetSamples);
                const qint64 last = std::min<qint64>(d.size(), lastGlobal - r.windowOffsetSamples);
                if (last <= first) continue;
                QPolygonF poly;
                const qint64 step = std::max<qint64>(1, (last - first) / std::max(1, width()));
                for (qint64 k = first; k < last; k += step) {
                    const double t = double(r.windowOffsetSamples + k) / r.signal.nativeFs;
                    poly << QPointF(x(t), mid - d[k] * scale);
                }
                p.setPen(QPen(QColor("#087FC4"), 1));
                p.drawPolyline(poly);
                p.setPen(QPen(QColor("#303B45")));
                p.drawText(8, int(rowH * row) + 16,
                           (multiLead ? QString() : r.sourceKey + " · ") +
                           r.channels.value(leadIndex).canonicalLead);
            }
        }
        // Attention overlays: translucent orange bands, no decorative dots.
        for (const auto& a : attention) {
            const double fs = fsFor(a);
            if (fs <= 0.0) continue;
            const double t0 = a.sampleStart / fs, t1 = a.sampleEnd / fs;
            if (t1 < start || t0 > start + span) continue;
            double y0 = 0.0, y1 = double(height());
            if (!a.recordKey.isEmpty()) {
                for (int i = 0; i < records.size(); ++i) {
                    if (records[i].sourceKey == a.recordKey) {
                        y0 = i * rowH; y1 = (i + 1) * rowH;
                        break;
                    }
                }
            }
            QColor c("#E8A23A");
            c.setAlphaF(std::clamp(a.score, 0.05, 0.5));
            p.fillRect(QRectF(x(t0), y0, x(t1) - x(t0), y1 - y0), c);
        }
        p.setPen(QPen(QColor("#00C6CE"), 2));
        p.drawLine(QPointF(x(cursor), 0), QPointF(x(cursor), height()));
    }
    void mousePressEvent(QMouseEvent* e) override {
        cursor = start + e->position().x() / width() * span;
        update();
    }
    void wheelEvent(QWheelEvent* e) override {
        const double k = e->angleDelta().y() > 0 ? 1.25 : 0.8;
        if (e->modifiers() & Qt::ControlModifier) {
            const int rows = showAllLeads && records.size() == 1
                                 ? int(records[0].signal.channels.size()) : int(records.size());
            const int row = std::clamp(int(e->position().y() / height() * rows), 0, std::max(0, rows - 1));
            if (row >= verticalScales.size()) verticalScales.resize(row + 1, 1.0);
            verticalScales[row] = std::clamp(verticalScales[row] * k, 0.1, 20.0);
        } else span = std::clamp(span / k, 0.25, 600.0);
        update();
    }
};

class Workstation : public QWidget
{
public:
    TrackView* view = new TrackView;
    QListWidget* pool = new QListWidget;
    QHash<QString, QVector<AttentionRegion>> attentionByKey;
    IRecordRepository* repository = nullptr;
    void setRepository(IRecordRepository* repo) { repository = repo; }

    Workstation() {
        auto* h = new QHBoxLayout(this);
        pool->setFixedWidth(190);
        auto* v = new QVBoxLayout;
        auto* bar = new QHBoxLayout;
        auto* add = new QPushButton("Добавить запись");
        bar->addWidget(add);
        bar->addWidget(new QLabel("Колесо: время, Ctrl + колесо: амплитуда"), 1);
        v->addLayout(bar);
        v->addWidget(view, 1);
        h->addWidget(pool);
        h->addLayout(v, 1);
        connect(add, &QPushButton::clicked, this, [this] {
            const QString path = QFileDialog::getOpenFileName(this, "Запись WFDB", {}, "*.hea");
            if (!path.isEmpty()) QMessageBox::information(this, "Запись", "Выберите запись в Библиотеке записей: " + path);
        });
    }
    bool openRecord(const EcgRecord& r) {
        if (view->records.size() >= 6 || r.signal.channels.isEmpty()) return false;
        view->records << r;
        view->verticalScales << 1.0;
        pool->addItem(r.sourceKey);
        pool->setCurrentRow(pool->count() - 1);
        view->setAttention(attentionByKey.value(r.sourceKey));
        view->update();
        return true;
    }
    void setAttentionFor(const QString& key, const QVector<AttentionRegion>& regions) {
        QVector<AttentionRegion> tagged = regions;
        for (auto& a : tagged) a.recordKey = key;
        attentionByKey[key] = tagged;
        for (const auto& r : view->records)
            if (r.sourceKey == key) view->setAttention(tagged);
    }
    int trackCount() const { return view->records.size(); }
    void saveSession(const QString& path) {
        QJsonObject o;
        o["start"] = view->start; o["span"] = view->span;
        QJsonArray keys;
        for (const auto& r : view->records) keys << r.sourceKey;
        o["records"] = keys;
        QFile f(path);
        if (f.open(QIODevice::WriteOnly)) f.write(QJsonDocument(o).toJson());
    }
    bool loadSession(const QString& path) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) return false;
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        view->start = o.value("start").toDouble();
        view->span = o.value("span").toDouble(5.0);
        view->records.clear();
        view->verticalScales.clear();
        pool->clear();
        if (repository) {
            const auto all = repository->records();
            for (const auto& key : o.value("records").toArray()) {
                EcgRecord loaded;
                bool found = repository->loadSignal(key.toString(), &loaded, nullptr);
                if (!found) {
                    for (const auto& r : all)
                        if (r.sourceKey == key.toString()) { loaded = r; found = true; break; }
                }
                if (found && view->records.size() < 6) {
                    view->records << loaded;
                    view->verticalScales << 1.0;
                    pool->addItem(loaded.sourceKey);
                }
            }
        }
        view->update();
        return true;
    }
};
