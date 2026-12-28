#pragma once
#include <QtWidgets>
#include "gui/common/ui_kit.h"
#include "gui/common/icons.h"
#include "gui/workstation/workstation.h"
#include "gui/common/charts.h"
#include "ports/ports.h"
#include "ports/signal_storage.h"
#include "adapters/storage/hdf5_signal_storage.h"
#include "app/app_state.h"
#include "analysis/signal/resampler.h"
#include <functional>
#include <algorithm>
#include <cmath>

class DropTrackView : public TrackView
{
public:
    std::function<void(const QString&)> onDrop;
    std::function<void()> onCursor;
    std::function<void()> onViewChanged;
    DropTrackView() { setAcceptDrops(true); }
    void mousePressEvent(QMouseEvent* e) override {
        TrackView::mousePressEvent(e);
        if (onCursor) onCursor();
    }
protected:
    void wheelEvent(QWheelEvent* e) override {
        TrackView::wheelEvent(e);
        if (onViewChanged) onViewChanged();
    }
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
    WorkstationPage(IRecordRepository* repo, QSharedPointer<AppState> state,
                    std::function<void(int)> navigate = {}, QWidget* parent = nullptr)
        : QWidget(parent), m_repo(repo), m_state(std::move(state)), m_navigate(std::move(navigate))
    {
        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(8, 8, 8, 8);
        root->setSpacing(6);

        auto* top = new QHBoxLayout;
        auto* add = new QPushButton(ico::make(ico::Kind::Add), "+ Добавить запись");
        auto* save = new QPushButton(ico::make(ico::Kind::Save), "Сохранить сессию");
        m_play = new QPushButton(ico::make(ico::Kind::Play), "Воспроизвести");
        m_play->setProperty("role", "primary");
        m_stop = new QPushButton(ico::make(ico::Kind::Stop), "Стоп");
        m_delete = new QPushButton(ico::make(ico::Kind::Delete), "Удалить запись");
        m_speed = new QComboBox;
        m_speed->addItems({"0.25x", "0.5x", "1x", "2x", "4x"});
        m_speed->setCurrentIndex(2);
        m_position = ui::label("00:00.000");
        m_grid = new QCheckBox("Сетка ЭКГ");
        m_grid->setChecked(true);
        m_allLeads = new QCheckBox("Все отведения");
        m_allLeads->setChecked(false);
        connect(m_allLeads, &QCheckBox::toggled, this, [this](bool on) {
            m_view->setShowAllLeads(on);
            if (on) m_view->verticalScales.clear();
        });
        if (m_allLeads->isChecked()) m_view->setShowAllLeads(true);
        top->addWidget(add); top->addWidget(save); top->addWidget(m_play); top->addWidget(m_stop);
        top->addWidget(m_delete); top->addWidget(m_speed); top->addWidget(m_position);
        top->addWidget(m_grid); top->addWidget(m_allLeads); top->addStretch();
        root->addLayout(top);

        auto* body = new QHBoxLayout;
        // Pool
        auto* left = new QVBoxLayout;
        left->addWidget(ui::label("Пул ЭКГ", "section"));
        m_search = new QLineEdit;
        m_search->setPlaceholderText("Поиск записей...");
        left->addWidget(m_search);
        auto* filters = new QHBoxLayout;
        m_poolFilters = new QButtonGroup(this);
        const QStringList filterNames{"Все", "12 отв.", "500 Гц", "VT / AF"};
        for (int i = 0; i < filterNames.size(); ++i) {
            auto* chip = ui::chip(filterNames[i]);
            chip->setChecked(i == 0);
            chip->setToolTip(filterNames[i]);
            m_poolFilters->addButton(chip, i);
            filters->addWidget(chip);
        }
        connect(m_poolFilters, &QButtonGroup::idClicked, this, &WorkstationPage::applyPoolFilter);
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
        for (auto* c : m_leadChecks)
            connect(c, &QCheckBox::toggled, this, &WorkstationPage::applyLeads);
        right->addLayout(leads);
        right->addWidget(ui::label("Операции", "section"));
        auto* ops = new QHBoxLayout;
        m_opFilters = new QButtonGroup(this);
        const QStringList opNames{"Частота", "Отведения", "Фильтрация"};
        for (int i = 0; i < opNames.size(); ++i) {
            auto* chip = ui::chip(opNames[i]);
            chip->setChecked(i == 0);
            m_opFilters->addButton(chip, i);
            ops->addWidget(chip);
        }
        connect(m_opFilters, &QButtonGroup::idClicked, this, [this](int id) {
            if (id == 0 && m_navigate) m_navigate(4);
            else if (id == 2) QMessageBox::information(this, "Фильтрация", "Фильтры доступны в разделе «Сигнальная обработка».");
        });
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
        inspector->setFixedWidth(340);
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
        m_windowTimer = new QTimer(this);
        m_windowTimer->setSingleShot(true);
        connect(m_windowTimer, &QTimer::timeout, this, &WorkstationPage::refreshVisibleWindows);
        connect(m_scroll, &QScrollBar::valueChanged, this, [this](int v) {
            m_view->setStart(v / 10.0);
            updatePosition();
            scheduleWindowRefresh();
        });
        m_view->onViewChanged = [this] {
            updatePosition();
            scheduleWindowRefresh();
        };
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
        connect(m_delete, &QPushButton::clicked, this, [this] {
            const int row = m_pool->currentRow();
            if (row < 0) return;
            const QString key = m_pool->item(row)->text();
            if (QMessageBox::question(this, "Удалить запись?",
                                      "Удалить запись " + key + " из проекта? Исходные файлы не удаляются.",
                                      QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) return;
            m_repo->removeByKey(key);
            m_state->deletedKeys << key;
            m_state->recentTasks.prepend("Удалена запись: " + key);
            for (int i = m_tracks.size() - 1; i >= 0; --i)
                if (m_tracks[i].sourceKey == key) m_tracks.remove(i);
            m_view->setRecords(m_tracks);
            refresh();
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
        // При старте не показываем модальные ошибки и не загружаем записи
        // с отсутствующим HDF5 (например, после очистки временных файлов).
        const int initialTracks = m_state->mode == WorkspaceMode::Integrated ? 1 : 3;
        for (int i = 0; i < m_summaries.size() && m_tracks.size() < initialTracks; ++i)
            if (m_summaries[i].storageAvailable) addByKey(m_summaries[i].sourceKey, true);
    }

    void refresh() { reloadPool(); }
    void setDefaultAllLeads(bool on)
    {
        m_allLeads->setChecked(on);
        m_view->setShowAllLeads(on);
    }
    void openPath(const QString& path)
    {
        const QString key = QFile::exists(path) ? QFileInfo(path).completeBaseName() : path;
        addByKey(key);
    }

private:
    void reloadPool()
    {
        m_summaryByKey.clear();
        m_summaries = m_repo ? m_repo->summaries() : QVector<RecordSummary>{};
        for (const auto& d : m_state->derivedSignals) {
            RecordSummary s;
            s.sourceKey = d.sourceKey;
            s.datasetName = d.datasetId;
            s.channelCount = d.channels.size();
            s.nativeFs = d.signal.nativeFs;
            s.sampleCount = d.signal.channels.isEmpty() ? 0 : d.signal.channels.first().size();
            s.representation = "derived";
            m_summaries << s;
        }
        for (const auto& s : m_summaries) m_summaryByKey.insert(s.sourceKey, s);
        m_pool->clear();
        for (const auto& s : m_summaries) {
            auto* item = new QListWidgetItem(s.sourceKey);
            item->setData(Qt::UserRole, s.sourceKey);
            item->setToolTip(QString("%1 · %2 отв. · %3 Гц · %4%5")
                             .arg(s.datasetName).arg(s.channelCount)
                             .arg(s.nativeFs, 0, 'f', 0)
                             .arg(s.mappingStatus.isEmpty() ? "демо" : s.mappingStatus)
                             .arg(s.storageAvailable ? "" : " · HDF5 недоступен"));
            m_pool->addItem(item);
        }
        if (!m_tracks.isEmpty()) {
            m_view->setRecords(m_tracks);
            updateStatus();
        }
    }

    void addByKey(const QString& key, bool silent = false)
    {
        if (m_tracks.size() >= 6) return;
        EcgRecord r;
        if (m_derived.contains(key)) {
            r = m_derived.value(key);
        } else if (m_state->mode == WorkspaceMode::Integrated) {
            QString error;
            if (!readWindow(key, &r, &error)) {
                if (!silent) QMessageBox::warning(this, "Загрузка записи", error);
                return;
            }
        } else {
            QString error;
            if (!m_repo || !m_repo->loadSignal(key, &r, &error)) {
                if (!silent) QMessageBox::warning(this, "Загрузка записи", error.isEmpty() ? "Не удалось загрузить сигнал" : error);
                return;
            }
        }
        const auto oldLeads = m_view->leads;
        const auto oldScales = m_view->verticalScales;
        m_tracks << r;
        m_view->setRecords(m_tracks);
        m_view->leads = oldLeads;
        m_view->verticalScales = oldScales;
        const double totalDuration = m_summaryByKey.value(key).sampleCount > 0
            ? double(m_summaryByKey.value(key).sampleCount) / std::max(1.0, r.signal.nativeFs)
            : r.duration();
        m_scroll->setRange(0, int(std::max(0.0, totalDuration - m_view->span) * 10));
        updateInspector(r);
        updateStatus();
    }

    bool readWindow(const QString& key, EcgRecord* out, QString* error)
    {
        const RecordSummary s = m_summaryByKey.value(key);
        const double fs = std::max(1.0, s.nativeFs);
        SignalReadRequest req;
        req.sourceKey = key;
        req.startSample = qint64(std::max(0.0, m_view->start - 0.5) * fs);
        req.sampleCount = qint64((m_view->span + 1.0) * fs);
        SignalReadResult block;
        if (!m_storage.readBlock(req, &block, error)) return false;
        out->sourceKey = key;
        out->datasetId = s.datasetName;
        out->signal.nativeFs = block.samplingRateHz;
        out->signal.channels = block.samples;
        out->windowOffsetSamples = block.actualStartSample;
        out->totalSamples = block.totalSamples;
        out->channels.clear();
        for (int c = 0; c < block.channelNames.size(); ++c) {
            Channel ch;
            ch.index = c;
            ch.sourceName = block.channelNames[c];
            ch.canonicalLead = block.channelNames[c];
            ch.unit = "mV";
            out->channels << ch;
        }
        return true;
    }

    void scheduleWindowRefresh()
    {
        if (m_state->mode == WorkspaceMode::Integrated && !m_tracks.isEmpty())
            m_windowTimer->start(120);
    }

    void refreshVisibleWindows()
    {
        if (m_state->mode != WorkspaceMode::Integrated || m_tracks.isEmpty()) return;
        const auto oldLeads = m_view->leads;
        const auto oldScales = m_view->verticalScales;
        QString error;
        for (int i = 0; i < m_tracks.size(); ++i) {
            if (m_derived.contains(m_tracks[i].sourceKey)) continue;
            EcgRecord updated;
            if (readWindow(m_tracks[i].sourceKey, &updated, &error))
                m_tracks[i] = updated;
        }
        m_view->setRecords(m_tracks);
        m_view->leads = oldLeads;
        m_view->verticalScales = oldScales;
        for (const auto& r : m_tracks) {
            const double total = r.totalSamples > 0
                ? double(r.totalSamples) / std::max(1.0, r.signal.nativeFs) : r.duration();
            m_scroll->setRange(0, int(std::max(0.0, total - m_view->span) * 10));
        }
        updateStatus();
    }

    void applyPoolFilter(int id)
    {
        const QString text = m_search->text();
        for (int i = 0; i < m_pool->count(); ++i) {
            auto* item = m_pool->item(i);
            const RecordSummary s = m_summaryByKey.value(item->text());
            bool show = item->text().contains(text, Qt::CaseInsensitive);
            if (id == 1) show = show && s.channelCount == 12;
            if (id == 2) show = show && std::abs(s.nativeFs - 500.0) < 1.0;
            if (id == 3) show = show && (s.datasetName.contains("MIT", Qt::CaseInsensitive));
            item->setHidden(!show);
        }
    }

    void applyLeads()
    {
        if (m_pool->currentRow() < 0) return;
        const QString key = m_pool->currentItem()->text();
        int track = -1;
        for (int i = 0; i < m_tracks.size(); ++i)
            if (m_tracks[i].sourceKey == key) { track = i; break; }
        if (track < 0) return;
        QVector<int> indices;
        for (int i = 0; i < m_leadChecks.size(); ++i)
            if (m_leadChecks[i]->isChecked()) indices << i;
        QVector<int> all = m_view->leads;
        all.resize(std::max<qsizetype>(all.size(), track + 1), 0);
        all[track] = indices.isEmpty() ? 0 : indices.first();
        m_view->setLeads(all);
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
        m_derived.insert(derived.sourceKey, derived);
        if (!m_summaryByKey.contains(derived.sourceKey)) {
            RecordSummary s;
            s.sourceKey = derived.sourceKey;
            s.datasetName = derived.datasetId;
            s.channelCount = derived.channels.size();
            s.nativeFs = derived.signal.nativeFs;
            s.sampleCount = derived.signal.channels.isEmpty() ? 0 : derived.signal.channels.first().size();
            s.representation = "derived";
            m_summaries << s;
            m_summaryByKey.insert(s.sourceKey, s);
            m_pool->addItem(derived.sourceKey);
        }
        addByKey(derived.sourceKey);
    }

    void updatePosition()
    {
        const int ms = int(m_view->cursor * 1000);
        m_position->setText(QString("%1:%2.%3").arg(ms / 60000).arg((ms / 1000) % 60, 2, 10, QChar('0')).arg(ms % 1000, 3, 10, QChar('0')));
    }

    void updateStatus()
    {
        qint64 loadedSamples = 0, totalSamples = 0;
        for (const auto& r : m_tracks) {
            for (const auto& ch : r.signal.channels) loadedSamples += ch.size();
            totalSamples += r.totalSamples > 0 ? r.totalSamples : (r.signal.channels.isEmpty() ? 0 : r.signal.channels.first().size());
        }
        m_status->setText(QString("Готово · %1 записей · %2 дорожек · окно: %3 / %4 отсчётов")
            .arg(m_summaries.size()).arg(m_tracks.size())
            .arg(loadedSamples).arg(totalSamples));
        m_tracksTitle->setText(QString("Дорожки: %1").arg(m_tracks.size()));
    }

    IRecordRepository* m_repo;
    QSharedPointer<AppState> m_state;
    std::function<void(int)> m_navigate;
    QHash<QString, RecordSummary> m_summaryByKey;
    QHash<QString, EcgRecord> m_derived;
    QButtonGroup *m_poolFilters, *m_opFilters;
    QVector<RecordSummary> m_summaries;
    QVector<EcgRecord> m_tracks;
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
    QPushButton *m_play, *m_stop, *m_apply, *m_delete;
    QComboBox* m_speed;
    QCheckBox *m_grid, *m_allLeads;
    QTimer *m_timer, *m_windowTimer;
    Hdf5SignalStorage m_storage;
};
