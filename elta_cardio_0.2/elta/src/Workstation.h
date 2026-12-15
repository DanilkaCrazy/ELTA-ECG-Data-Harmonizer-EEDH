#pragma once
#include <QtWidgets>
#include <algorithm>
#include <cmath>
#include <functional>

struct Record {
    QString name;
    double fs = 250;
    QStringList leads, units;
    QList<QList<float>> data;
    int lead = 0;
    double duration() const { return data.value(lead).size() / fs; }
};

// WFDB, форматы 16 (в том числе MAT у Chapman, 16+24) и 212.
inline bool readWfdb(const QString& path, Record& r) {
    QFile h(path);
    if (!h.open(QIODevice::ReadOnly)) return false;
    QList<QStringList> lines;
    while (!h.atEnd()) {
        const QString s = QString::fromUtf8(h.readLine()).simplified();
        if (!s.isEmpty() && !s.startsWith('#')) lines << s.split(' ');
    }
    if (lines.isEmpty() || lines[0].size() < 2) return false;
    const int n = lines[0][1].toInt();
    if (n < 1 || lines.size() <= n) return false;
    r.name = QFileInfo(path).completeBaseName();
    r.fs = lines[0].value(2, "250").section('/', 0, 0).toDouble();
    if (r.fs <= 0) return false;
    r.data.resize(n);
    QMap<QString, QList<int>> files;
    for (int i = 0; i < n; ++i) {
        if (lines[i + 1].size() < 2) return false;
        files[lines[i + 1][0]] << i;
        const QString g = lines[i + 1].value(2);
        r.units << (g.section('(', 0, 0).section('/', 0, 0).toDouble() > 0 ? "мВ" : "ADU");
        if (g.contains('/') && r.units[i] == "мВ") r.units[i] = g.section('/', 1);
        const QString name = lines[i + 1].mid(8).join(' ');
        r.leads << (name.isEmpty() ? QString("Канал %1").arg(i + 1) : name);
    }
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        const QList<int>& ch = it.value();
        const QString fmt = lines[ch[0] + 1][1];
        const int type = fmt.section('+', 0, 0).toInt();   // x и : дают 0
        QFile f(QFileInfo(path).path() + '/' + it.key());
        if ((type != 16 && type != 212) || !f.open(QIODevice::ReadOnly) || f.size() > 64'000'000) return false;
        f.seek(fmt.section('+', 1).toLongLong());
        const QByteArray bytes = f.readAll();
        const auto* b = reinterpret_cast<const uchar*>(bytes.constData());
        qsizetype k = 0;
        auto add = [&](int v) {
            const int c = ch[k++ % ch.size()];
            const QStringList& s = lines[c + 1];
            const QString g = s.value(2);
            double gain = g.section('(', 0, 0).section('/', 0, 0).toDouble(), zero = 0;
            if (gain > 0) zero = g.contains('(') ? g.section('(', 1).section(')', 0, 0).toDouble() : s.value(4).toDouble();
            else gain = 1;  // gain неизвестен: без калибровки
            r.data[c] << (v == (type == 16 ? -32768 : -2048) ? NAN : float((v - zero) / gain));
        };
        if (type == 16)
            for (qsizetype i = 0; i + 1 < bytes.size(); i += 2) add(qint16(b[i] | (b[i + 1] << 8)));
        else
            for (qsizetype i = 0; i + 2 < bytes.size(); i += 3) {
                auto sign = [](int v) { return v > 2047 ? v - 4096 : v; };
                add(sign(b[i] | ((b[i + 1] & 0x0F) << 8)));
                add(sign(b[i + 2] | ((b[i + 1] & 0xF0) << 4)));
            }
    }
    return true;
}

class TrackView : public QWidget {
public:
    QList<Record> records;
    double start = 0, span = 5, cursor = 0, amp = 1;
    bool grid = true;
    std::function<void()> changed;
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), Qt::white);
        auto x = [&](double t) { return (t - start) / span * width(); };
        if (grid) {
            p.setPen(QColor("#DCE8ED"));
            for (double t = std::floor(start * 5) / 5; t < start + span; t += 0.2) p.drawLine(QPointF(x(t), 0), QPointF(x(t), height()));
            for (int y = 0; y < height(); y += 20) p.drawLine(0, y, width(), y);
        }
        for (int i = 0; i < records.size(); ++i) {
            const Record& r = records[i];
            const auto& d = r.data[r.lead];
            const double rowH = double(height()) / records.size(), mid = rowH * (i + 0.5);
            const qsizetype first = qsizetype(start * r.fs), last = std::min(d.size(), qsizetype((start + span) * r.fs) + 1);
            double sum = 0; qsizetype count = 0;
            for (qsizetype k = first; k < last; ++k) if (std::isfinite(d[k])) { sum += d[k]; ++count; }
            const double mean = count ? sum / count : 0, scale = rowH / 4 * amp;
            auto pt = [&](qsizetype k, float v) { return QPointF(x(k / r.fs), mid - (v - mean) * scale); };
            p.setPen(QColor("#087FC4"));
            QPolygonF line;
            const qsizetype step = std::max<qsizetype>(1, (last - first) / std::max(1, width()));
            for (qsizetype k = first; k < last; k += step) {
                const auto [lo, hi] = std::minmax_element(d.begin() + k, d.begin() + std::min(k + step, last));
                if (!std::isfinite(*lo) || !std::isfinite(*hi)) { p.drawPolyline(line); line.clear(); continue; }
                line << pt(k, *lo);
                if (step > 1) line << pt(k, *hi);
            }
            p.drawPolyline(line);
            const qsizetype c = qsizetype(cursor * r.fs);
            p.setPen(QColor("#303B45"));
            p.drawText(8, int(rowH * i) + 18, QString("%1  %2, %3 Гц%4").arg(r.name, r.leads[r.lead]).arg(r.fs)
                .arg(c < d.size() ? QString("  |  отсчёт %1: %2 %3").arg(c).arg(d[c], 0, 'f', 3).arg(r.units[r.lead]) : QString()));
        }
        p.setPen(QPen(QColor("#00C6CE"), 2));
        p.drawLine(QPointF(x(cursor), 0), QPointF(x(cursor), height()));
    }
    void mousePressEvent(QMouseEvent* e) override { cursor = start + e->position().x() / width() * span; update(); }
    void wheelEvent(QWheelEvent* e) override {
        const double k = e->angleDelta().y() > 0 ? 1.25 : 0.8;
        if (e->modifiers() & Qt::ControlModifier) amp = std::clamp(amp * k, 0.1, 20.0);
        else span = std::clamp(span / k, 0.5, 60.0);
        update();
    }
};

class Workstation : public QWidget {
    QListWidget* pool = new QListWidget;
    TrackView* view = new TrackView;
    QComboBox* leads = new QComboBox;
public:
    Workstation() {
        auto* h = new QHBoxLayout(this);
        auto* v = new QVBoxLayout;
        auto* bar = new QHBoxLayout;
        auto* play = new QPushButton("Воспроизвести");
        auto* grid = new QCheckBox("Сетка ЭКГ");
        auto* scroll = new QScrollBar(Qt::Horizontal);
        auto* timer = new QTimer(this);
        grid->setChecked(true);
        pool->setFixedWidth(180);
        bar->addWidget(play);
        bar->addWidget(leads);
        bar->addWidget(grid);
        bar->addWidget(new QLabel("Колесо: время, Ctrl + колесо: амплитуда"), 1);
        v->addLayout(bar);
        v->addWidget(view, 1);
        v->addWidget(scroll);
        h->addWidget(pool);
        h->addLayout(v, 1);
        connect(grid, &QCheckBox::toggled, this, [this](bool on) { view->grid = on; view->update(); });
        connect(scroll, &QScrollBar::valueChanged, this, [this](int s) { view->start = s / 10.0; view->update(); });
        connect(pool, &QListWidget::currentRowChanged, this, [this](int row) {
            if (row < 0) return;
            const QSignalBlocker block(leads);
            leads->clear();
            leads->addItems(view->records[row].leads);
            leads->setCurrentIndex(view->records[row].lead);
        });
        connect(leads, &QComboBox::currentIndexChanged, this, [this](int i) {
            if (i >= 0 && pool->currentRow() >= 0) { view->records[pool->currentRow()].lead = i; view->update(); }
        });
        connect(play, &QPushButton::clicked, this, [=] {
            if (timer->isActive()) timer->stop(); else timer->start(40);
            play->setText(timer->isActive() ? "Пауза" : "Воспроизвести");
        });
        connect(timer, &QTimer::timeout, this, [=, this] {
            view->cursor += 0.04;
            if (view->cursor > view->start + view->span) scroll->setValue(int(view->cursor * 10));
            double end = 0;
            for (const auto& r : view->records) end = std::max(end, r.duration());
            if (view->cursor >= end) { view->cursor = 0; scroll->setValue(0); play->click(); }
            view->update();
        });
        view->changed = [=, this] {
            double end = 0;
            for (const auto& r : view->records) end = std::max(end, r.duration());
            scroll->setRange(0, int(end * 10));
        };
    }
    bool open(const QString& path) {
        Record r;
        if (view->records.size() >= 6 || !path.endsWith(".hea", Qt::CaseInsensitive) || !readWfdb(path, r)) {
            QMessageBox::warning(this, "Запись не открыта", "Поддерживаются записи WFDB (.hea) форматов 16 и 212, не более 6 дорожек.");
            return false;
        }
        view->records << r;
        pool->addItem(r.name);
        pool->setCurrentRow(pool->count() - 1);
        view->changed();
        view->update();
        return true;
    }
};
