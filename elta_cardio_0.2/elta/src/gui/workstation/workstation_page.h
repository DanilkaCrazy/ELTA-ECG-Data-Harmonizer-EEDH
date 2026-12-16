#pragma once
#include <QtWidgets>
#include "gui/common/ui_kit.h"
#include "gui/workstation/workstation.h"
#include "gui/common/charts.h"
#include "ports/ports.h"
#include "app/app_state.h"
#include "analysis/signal/resampler.h"
#include <functional>
#include <algorithm>

class DropTrackView : public TrackView
{
public:
    std::function<void(const QString&)> onDrop;
    std::function<void()> onCursor;
    DropTrackView() { setAcceptDrops(true); }
    void mousePressEvent(QMouseEvent* e) override {
        TrackView::mousePressEvent(e);
        if (onCursor) onCursor();
    }
protected:
    void dragEnterEvent(QDragEnterEvent* e) override {
        if (e->mimeData()->hasText()) e->acceptProposedAction();
    }
    void dropEvent(QDropEvent* e) override {
        if (onDrop) onDrop(e->mimeData()->text());
        e->acceptProposedAction();
    }
};

class WorkstationPage : public QWidget
{
public:
    WorkstationPage(IRecordRepository* repo, QSharedPointer<AppState> state, QWidget* parent = nullptr)
        : QWidget(parent), m_repo(repo), m_state(std::move(state))
    {
        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(8, 8, 8, 8);
        root->setSpacing(6);

        auto* top = new QHBoxLayout;
        auto* add = new QPushButton("+ Добавить запись");
        auto* save = new QPushButton("Сохранить сессию");
        m_play = ui::primary("Воспроизвести");
        m_stop = new QPushButton("Стоп");
        m_speed = new QComboBox;
        m_speed->addItems({"0.25x", "0.5x", "1x", "2x", "4x"});
        m_speed->setCurrentIndex(2);
        m_position = ui::label("00:00.000");
        m_grid = new QCheckBox("Сетка ЭКГ");
        m_grid->setChecked(true);
        top->addWidget(add); top->addWidget(save); top->addWidget(m_play); top->addWidget(m_stop);
        top->addWidget(m_speed); top->addWidget(m_position); top->addWidget(m_grid); top->addStretch();
        root->addLayout(top);

        auto* body = new QHBoxLayout;
        // Pool
        auto* left = new QVBoxLayout;
        left->addWidget(ui::label("Пул ЭКГ", "section"));
        m_search = new QLineEdit;
        m_search->setPlaceholderText("Поиск записей...");
        left->addWidget(m_search);
        auto* filters = new QHBoxLayout;
        for (const auto& name : {"Все", "12 отв.", "500 Гц", "VT / AF"})
            filters->addWidget(ui::chip(name));
        left->addLayout(filters);
        m_pool = new QListWidget;
        m_pool->setDragEnabled(true);
        m_pool->setDragDropMode(QAbstractItemView::DragOnly);
        left->addWidget(m_pool, 1);
        left->addWidget(ui::label("Перетащите запись на дорожку", "muted"));
        auto* poolWidget = new QWidget;
        poolWidget->setLayout(left);
        poolWidget->setFixedWidth(210);
        body->addWidget(poolWidget);

        // Tracks
        auto* center = new QVBoxLayout;
        auto* tracksHead = new QHBoxLayout;
        m_tracksTitle = ui::label("Дорожки: 0", "section");
        tracksHead->addWidget(m_tracksTitle);
        tracksHead->addStretch();
        tracksHead->addWidget(ui::label("Колесо: время, Ctrl + колесо: амплитуда", "muted"));
        center->addLayout(tracksHead);
        m_view = new DropTrackView;
        m_view->grid = true;
        m_view->setRecords({});
        m_view->onDrop = [this](const QString& key) { addByKey(key); };
        center->addWidget(m_view, 1);
        m_scroll = new QScrollBar(Qt::Horizontal);
        m_scroll->setRange(0, 0);
        center->addWidget(m_scroll);
        auto* centerWidget = new QWidget;
        centerWidget->setLayout(center);
        body->addWidget(centerWidget, 1);

        // Inspector
        auto* right = new QVBoxLayout;
        right->addWidget(ui::label("Инспектор", "section"));
        m_inspectorTitle = ui::label("Запись не выбрана", "section");
        right->addWidget(m_inspectorTitle);
        m_params = ui::card();
        right->addWidget(m_params);
        right->addWidget(ui::label("Отображаемые отведения", "section"));
        auto* leads = new QGridLayout;
        m_leadChecks.clear();
        const QStringList names{"I", "II", "III", "aVR", "aVL", "aVF", "V1", "V2", "V3", "V4", "V5", "V6"};
        for (int i = 0; i < names.size(); ++i) {
            auto* c = new QCheckBox(names[i]);
            c->setChecked(names[i] == "II" || names[i] == "aVR" || names[i] == "aVL");
            m_leadChecks << c;
            leads->addWidget(c, i / 6, i % 6);
        }
        right->addLayout(leads);
        right->addWidget(ui::label("Операции", "section"));
        auto* ops = new QHBoxLayout;
        for (const auto& name : {"Частота", "Отведения", "Фильтрация"})
            ops->addWidget(ui::chip(name));
        right->addLayout(ops);
        right->addWidget(ui::label("Нормализация"));
        right->addWidget(ui::label("Сегментация"));
        m_targetFs = new QSpinBox;
        m_targetFs->setRange(50, 2000);
        m_targetFs->setValue(250);
        right->addWidget(ui::label("Целевая частота, Гц"));
        right->addWidget(m_targetFs);
        m_antiAlias = new QCheckBox("Антиалиасинговая фильтрация включена по умолчанию");
        m_antiAlias->setChecked(true);
        right->addWidget(m_antiAlias);
        m_scope = new QComboBox;
        m_scope->addItems({"В выбранной записи", "Выбранным записям", "Всему проекту"});
        right->addWidget(m_scope);
        m_apply = ui::primary("Применить обработку");
        right->addWidget(m_apply);
        right->addStretch();
        auto* inspector = new QWidget;
        inspector->setLayout(right);
        inspector->setFixedWidth(300);
        auto* scrollArea = new QScrollArea;
        scrollArea->setWidget(inspector);
        scrollArea->setWidgetResizable(true);
        body->addWidget(scrollArea);

        root->addLayout(body);
        auto* status = new QHBoxLayout;
        m_status = ui::label("Готово · 0 записей · 0 дорожек", "muted");
        status->addWidget(m_status);
        status->addWidget(ui::label("Позиция: 00:00.000", "muted"));
        root->addLayout(status);

        connect(m_search, &QLineEdit::textChanged, this, [this](const QString& text) {
            for (int i = 0; i < m_pool->count(); ++i)
                m_pool->item(i)->setHidden(!m_pool->item(i)->text().contains(text, Qt::CaseInsensitive));
        });
        connect(m_pool, &QListWidget::currentRowChanged, this, [this](int row) {
            if (row >= 0 && row < m_tracks.size()) updateInspector(m_tracks[row]);
        });
        m_view->onCursor = [this] { updatePosition(); };
        connect(m_grid, &QCheckBox::toggled, this, [this](bool on) { m_view->grid = on; m_view->update(); });
        connect(m_scroll, &QScrollBar::valueChanged, this, [this](int v) { m_view->setStart(v / 10.0); });
        connect(m_play, &QPushButton::clicked, this, [this] {
            if (m_timer->isActive()) { m_timer->stop(); m_play->setText("Воспроизвести"); }
            else { m_timer->start(60); m_play->setText("Пауза"); }
        });
        connect(m_stop, &QPushButton::clicked, this, [this] {
            m_timer->stop(); m_play->setText("Воспроизвести"); m_view->cursor = 0; m_view->update();
        });
        m_timer = new QTimer(this);
        connect(m_timer, &QTimer::timeout, this, [this] {
            const double factor = m_speed->currentText().replace("x", "").toDouble();
            m_view->cursor += 0.06 * std::max(0.25, factor);
            double end = 0;
            for (const auto& r : m_tracks) end = std::max(end, r.duration());
            if (m_view->cursor > end) { m_view->cursor = 0; m_timer->stop(); m_play->setText("Воспроизвести"); }
            updatePosition();
            m_view->update();
        });
        connect(m_apply, &QPushButton::clicked, this, [this] { applyProcessing(); });
        connect(add, &QPushButton::clicked, this, [this] {
            if (m_pool->currentRow() >= 0) addByKey(m_pool->currentItem()->text());
        });
        connect(save, &QPushButton::clicked, this, [this] {
            const QString path = QFileDialog::getSaveFileName(this, "Сохранить сессию", {}, "*.json");
            if (path.isEmpty()) return;
            QJsonArray keys;
            for (const auto& r : m_tracks) keys << r.sourceKey;
            QJsonObject o; o["records"] = keys; o["start"] = m_view->start; o["span"] = m_view->span;
            QFile f(path);
            if (f.open(QIODevice::WriteOnly)) {
                f.write(QJsonDocument(o).toJson());
                m_state->recentTasks.prepend("Сессия сохранена: " + QFileInfo(path).fileName());
            }
        });
        reloadPool();
        for (int i = 0; i < 3 && i < m_records.size(); ++i) addByKey(m_records[i].sourceKey);
    }

    void refresh() { reloadPool(); }
    void openPath(const QString& path)
    {
        const QString key = QFileInfo(path).completeBaseName();
        addByKey(key);
    }

private:
    void reloadPool()
    {
        m_records = m_repo ? m_repo->records() : QVector<EcgRecord>{};
        m_pool->clear();
        for (const auto& r : m_records) {
            auto* item = new QListWidgetItem(r.sourceKey);
            item->setData(Qt::UserRole, r.sourceKey);
            item->setToolTip(QString("%1 · %2 отв. · %3 Гц")
                             .arg(r.datasetId).arg(r.channels.size()).arg(r.signal.nativeFs, 0, 'f', 0));
            m_pool->addItem(item);
        }
        if (!m_tracks.isEmpty()) {
            m_view->setRecords(m_tracks);
            updateStatus();
        }
    }

    void addByKey(const QString& key)
    {
        for (const auto& r : m_records)
            if (r.sourceKey == key && m_tracks.size() < 6) {
                m_tracks << r;
                m_view->setRecords(m_tracks);
                m_scroll->setRange(0, int(std::max(0.0, r.duration() - m_view->span) * 10));
                updateInspector(r);
                updateStatus();
                return;
            }
    }

    void updateInspector(const EcgRecord& r)
    {
        m_inspectorTitle->setText("Выбрана " + r.sourceKey);
        auto* layout = qobject_cast<QVBoxLayout*>(m_params->layout());
        while (layout->count()) { auto* item = layout->takeAt(0); delete item->widget(); delete item; }
        layout->addWidget(ui::label(QString("Частота дискретизации: %1 Гц").arg(r.signal.nativeFs, 0, 'f', 0)));
        layout->addWidget(ui::label(QString("Каналы: %1 отведений").arg(r.channels.size())));
        layout->addWidget(ui::label(QString("Длительность: %1 сек").arg(r.duration(), 0, 'f', 1)));
        m_targetFs->setValue(int(std::min(r.signal.nativeFs / 2.0, 250.0)));
    }

    void applyProcessing()
    {
        if (m_tracks.isEmpty()) { QMessageBox::information(this, "Обработка", "Сначала добавьте запись на дорожку"); return; }
        EcgRecord source = m_tracks.last();
        if (source.signal.channels.isEmpty()) return;
        EcgRecord derived = source;
        derived.id = QUuid::createUuid();
        derived.sourceKey = source.sourceKey + "_derived";
        const double target = m_targetFs->value();
        for (auto& ch : derived.signal.channels)
            ch = resampleSignal(ch, source.signal.nativeFs, target, m_antiAlias->isChecked());
        derived.signal.nativeFs = target;
        m_state->derivedSignals.insert(derived.sourceKey, derived);
        m_state->processingLog.insert(derived.sourceKey, target);
        m_state->recentTasks.prepend("Обработка: " + source.sourceKey + " → " + QString::number(target) + " Гц");
        bool known = false;
        for (const auto& r : m_records) known |= r.sourceKey == derived.sourceKey;
        if (!known) m_records << derived;
        addByKey(derived.sourceKey);
    }

    void updatePosition()
    {
        const int ms = int(m_view->cursor * 1000);
        m_position->setText(QString("%1:%2.%3").arg(ms / 60000).arg((ms / 1000) % 60, 2, 10, QChar('0')).arg(ms % 1000, 3, 10, QChar('0')));
    }

    void updateStatus()
    {
        m_status->setText(QString("Готово · %1 записей · %2 дорожек").arg(m_records.size()).arg(m_tracks.size()));
        m_tracksTitle->setText(QString("Дорожки: %1").arg(m_tracks.size()));
    }

    IRecordRepository* m_repo;
    QSharedPointer<AppState> m_state;
    QVector<EcgRecord> m_records, m_tracks;
    QListWidget* m_pool;
    QLineEdit* m_search;
    DropTrackView* m_view;
    QScrollBar* m_scroll;
    QLabel *m_inspectorTitle, *m_tracksTitle, *m_position, *m_status;
    QFrame* m_params;
    QVector<QCheckBox*> m_leadChecks;
    QSpinBox* m_targetFs;
    QCheckBox* m_antiAlias;
    QComboBox* m_scope;
    QPushButton *m_play, *m_stop, *m_apply;
    QComboBox* m_speed;
    QCheckBox* m_grid;
    QTimer* m_timer;
};
