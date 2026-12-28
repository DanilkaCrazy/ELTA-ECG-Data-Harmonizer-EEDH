#pragma once
#include <QtWidgets>
#include <QtConcurrent>
#include "gui/common/ui_kit.h"
#include "gui/common/icons.h"
#include "ports/ports.h"
#include "app/app_state.h"
#include "analysis/signal/resampler.h"
#include "adapters/storage/hdf5_signal_storage.h"
#include "app/derived_signal_service.h"
#include <cmath>

struct DerivedRunResult {
    bool ok = false;
    DerivedOutcome outcome;
    QString error;
};

class SignalProcessingPage : public QWidget
{
public:
    SignalProcessingPage(IRecordRepository* repo, QSharedPointer<AppState> state, QWidget* parent = nullptr)
        : QWidget(parent), m_repo(repo), m_state(std::move(state))
    {
        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(24, 20, 24, 20);
        root->setSpacing(14);
        auto* head = new QHBoxLayout;
        auto* left = new QVBoxLayout;
        left->addWidget(ui::label("Панель обработки сигналов", "title"));
        left->addWidget(ui::label("Неразрушающее преобразование сигналов: создаётся версия, оригинал сохраняется", "muted"));
        head->addLayout(left, 1);
        auto* history = new QPushButton("История версий (" + QString::number(m_state->processingLog.size()) + ")");
        connect(history, &QPushButton::clicked, this, [this] {
            QStringList lines;
            for (auto it = m_state->processingLog.cbegin(); it != m_state->processingLog.cend(); ++it)
                lines << it.key() + " → " + QString::number(it.value()) + " Гц";
            QMessageBox::information(this, "История версий", lines.isEmpty() ? "Версий пока нет" : lines.join("\n"));
        });
        head->addWidget(history);
        root->addLayout(head);

        auto* tabs = new QHBoxLayout;
        m_tabs = new QButtonGroup(this);
        const QStringList tabNames{"Частота", "Отведения", "Фильтры", "Амплитуда", "Нормализация", "Сегментации", "Контроль"};
        for (int i = 0; i < tabNames.size(); ++i) {
            auto* chip = ui::chip(tabNames[i]);
            chip->setChecked(i == 0);
            m_tabs->addButton(chip, i);
            tabs->addWidget(chip);
        }
        connect(m_tabs, &QButtonGroup::idClicked, this, [this, tabNames](int id) {
            m_tabInfo->setText(tabNames.value(id));
        });
        m_tabInfo = ui::label("Частота", "muted");
        tabs->addWidget(m_tabInfo);
        root->addLayout(tabs);

        auto* columns = new QHBoxLayout;
        columns->setSpacing(12);
        // Frequency card
        auto* freq = ui::card();
        auto* fl = qobject_cast<QVBoxLayout*>(freq->layout());
        fl->addWidget(ui::label("Преобразование частоты", "section"));
        fl->addWidget(ui::label("Запись"));
        m_records = new QComboBox;
        fl->addWidget(m_records);
        fl->addWidget(ui::label("Исходная частота"));
        m_sourceFs = ui::label("500 Гц", "number");
        fl->addWidget(m_sourceFs);
        fl->addWidget(ui::label("Целевая частота (Гц)"));
        m_target = new QSpinBox;
        m_target->setRange(50, 2000);
        m_target->setValue(250);
        fl->addWidget(m_target);
        m_info = ui::card();
        fl->addWidget(m_info);
        m_antiAlias = new QCheckBox("Применить антиалиасинговую фильтрацию перед понижением");
        m_antiAlias->setChecked(true);
        m_skip = new QCheckBox("Пропустить записи, уже соответствующие целевой частоте");
        m_skip->setChecked(true);
        fl->addWidget(m_antiAlias);
        fl->addWidget(m_skip);
        auto* previewRow = new QHBoxLayout;
        m_preview = new QPushButton(ico::make(ico::Kind::Scan), "Предварительный просмотр");
        m_apply = ui::primary("Применить преобразование");
        previewRow->addWidget(m_preview);
        previewRow->addWidget(m_apply);
        fl->addLayout(previewRow);
        columns->addWidget(freq, 1);

        // Leads card
        auto* leadsCard = ui::card();
        auto* ll = qobject_cast<QVBoxLayout*>(leadsCard->layout());
        ll->addWidget(ui::label("Управление отведениями", "section"));
        auto* tools = new QHBoxLayout;
        auto* all = new QPushButton("Выбрать все");
        auto* none = new QPushButton("Снять выбор");
        tools->addWidget(all); tools->addWidget(none); tools->addStretch();
        ll->addLayout(tools);
        m_leads = new QGridLayout;
        m_leadChecks.clear();
        const QStringList names{"I", "II", "III", "aVR", "aVL", "aVF", "V1", "V2", "V3", "V4", "V5", "V6"};
        for (int i = 0; i < names.size(); ++i) {
            auto* c = new QCheckBox(names[i]);
            c->setChecked(i != 3 && i != 4 && i != 5);
            m_leadChecks << c;
            m_leads->addWidget(c, i / 4, i % 4);
        }
        ll->addLayout(m_leads);
        ll->addWidget(ui::label("Операции с отведениями", "section"));
        m_selectExisting = new QPushButton("Выбрать существующие отведения");
        m_computeLeads = new QPushButton("Вычислить допустимые отведения");
        m_reconstruct = new QPushButton("Реконструировать отсутствующие отведения моделью");
        connect(m_selectExisting, &QPushButton::clicked, this, [this] {
            QStringList names;
            for (const auto& ch : m_current.channels) names << ch.canonicalLead;
            for (int i = 0; i < m_leadChecks.size(); ++i)
                m_leadChecks[i]->setChecked(names.contains(m_leadChecks[i]->text()));
        });
        connect(m_computeLeads, &QPushButton::clicked, this, [this] {
            for (auto* c : m_leadChecks) c->setChecked(true);
        });
        connect(m_reconstruct, &QPushButton::clicked, this, [this] {
            QMessageBox::information(this, "Реконструкция отведений",
                "Будущий ML-модуль. Реконструированные каналы помечаются synthetic/model_reconstructed и не изменяют исходную запись.");
        });
        ll->addWidget(m_selectExisting);
        ll->addWidget(m_computeLeads);
        ll->addWidget(m_reconstruct);
        m_leadInfo = ui::label("12 отведений · исходная запись не изменяется", "muted");
        ll->addWidget(m_leadInfo);
        ll->addStretch();
        columns->addWidget(leadsCard, 1);
        root->addLayout(columns);

        connect(all, &QPushButton::clicked, this, [this] { for (auto* c : m_leadChecks) c->setChecked(true); });
        connect(none, &QPushButton::clicked, this, [this] { for (auto* c : m_leadChecks) c->setChecked(false); });
        connect(m_records, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SignalProcessingPage::updateSource);
        connect(m_target, QOverload<int>::of(&QSpinBox::valueChanged), this, &SignalProcessingPage::preview);
        connect(m_preview, &QPushButton::clicked, this, &SignalProcessingPage::preview);
        m_derivedWatcher = new QFutureWatcher<DerivedRunResult>(this);
        connect(m_derivedWatcher, &QFutureWatcher<DerivedRunResult>::finished, this, [this] {
            m_apply->setEnabled(true);
            const DerivedRunResult res = m_derivedWatcher->result();
            if (!res.ok) {
                QMessageBox::warning(this, "Обработка", res.error);
                return;
            }
            m_state->recentTasks.prepend(QString("Производный сигнал: %1 (%2 Гц, %3 отв., run %4)")
                .arg(res.outcome.derivedKey).arg(res.outcome.fs)
                .arg(res.outcome.channelCount).arg(res.outcome.runId.left(8)));
            QMessageBox::information(this, "Обработка",
                "Создан производный сигнал " + res.outcome.derivedKey +
                "\nHDF5: " + res.outcome.storageUri +
                "\nЗаписан ecg_processing_run: " + res.outcome.runId);
            refresh();
        });
        connect(m_apply, &QPushButton::clicked, this, [this] {
            if (m_current.signal.channels.isEmpty()) return;
            if (m_state->mode == WorkspaceMode::Integrated) {
                QStringList selectedLeads;
                for (auto* c : m_leadChecks) if (c->isChecked()) selectedLeads << c->text();
                DerivedRequest d;
                d.sourceKey = m_records->currentText();
                d.operation = "RESAMPLE";
                d.targetFs = m_target->value();
                d.antiAlias = m_antiAlias->isChecked();
                d.channels = selectedLeads;
                m_apply->setEnabled(false);
                const auto future = QtConcurrent::run([this, d]() -> DerivedRunResult {
                    DerivedRunResult r;
                    DerivedSignalService service(&m_storage);
                    r.ok = service.createDerived(d, &r.outcome, &r.error);
                    return r;
                });
                m_derivedWatcher->setFuture(future);
                return;
            }
            const double target = m_target->value();
            if (m_skip->isChecked() && std::abs(m_current.signal.nativeFs - target) < 1e-6) {
                QMessageBox::information(this, "Обработка",
                                         "Частота уже совпадает с целевой; преобразование пропущено.");
                return;
            }
            QStringList selectedLeads;
            for (auto* c : m_leadChecks) if (c->isChecked()) selectedLeads << c->text();
            QVector<int> indices;
            for (int i = 0; i < m_current.channels.size(); ++i)
                if (selectedLeads.contains(m_current.channels[i].canonicalLead)) indices << i;
            EcgRecord derived = m_current;
            derived.id = QUuid::createUuid();
            derived.sourceKey = m_current.sourceKey + "_resampled";
            QVector<QVector<float>> outChannels;
            QVector<Channel> outMeta;
            for (int idx : indices) {
                if (idx < m_current.signal.channels.size()) {
                    outChannels << resampleSignal(m_current.signal.channels[idx],
                                                  m_current.signal.nativeFs, target,
                                                  m_antiAlias->isChecked());
                    outMeta << m_current.channels[idx];
                }
            }
            derived.signal.channels = outChannels;
            derived.channels = outMeta;
            derived.signal.nativeFs = target;
            m_state->derivedSignals.insert(derived.sourceKey, derived);
            m_state->processingLog.insert(derived.sourceKey, target);
            m_state->recentTasks.prepend("Ресемплинг: " + m_current.sourceKey + " → " +
                                         QString::number(target) + " Гц (" +
                                         QString::number(outChannels.size()) + " отв.)");
            QMessageBox::information(this, "Обработка", "Создана версия " + derived.sourceKey +
                                     ". Оригинал не изменён.");
        });
        reload();
    }

    void refresh() { reload(); }

private:
    void reload()
    {
        m_records->clear();
        m_summaries.clear();
        if (m_repo) {
            m_summaries = m_repo->summaries();
            for (const auto& s : m_summaries) m_records->addItem(s.sourceKey);
        }
        for (auto it = m_state->derivedSignals.cbegin(); it != m_state->derivedSignals.cend(); ++it)
            m_records->addItem(it.key());
        if (m_records->count() > 0) updateSource(0);
    }

    void updateSource(int index)
    {
        if (index < 0 || index >= m_records->count()) return;
        const QString key = m_records->itemText(index);
        if (m_state->derivedSignals.contains(key)) {
            m_current = m_state->derivedSignals.value(key);
        } else {
            m_current = EcgRecord{};
            m_current.sourceKey = key;
            if (index < m_summaries.size()) {
                m_current.datasetId = m_summaries[index].datasetName;
                m_current.signal.nativeFs = m_summaries[index].nativeFs;
                m_current.channels.resize(m_summaries[index].channelCount);
            }
            QString error;
            if (m_repo) m_repo->loadSignal(key, &m_current, &error);
        }
        m_sourceFs->setText(QString::number(m_current.signal.nativeFs, 'f', 0) + " Гц");
        const double preferred = m_state->activeProfile.name.isEmpty() ? 250.0 : m_state->activeProfile.targetFs;
        m_target->setValue(int(std::min(m_current.signal.nativeFs / 2.0, preferred)));
        preview();
    }

    void preview()
    {
        if (m_current.signal.channels.isEmpty()) return;
        const double from = m_current.signal.nativeFs, to = m_target->value();
        const int before = m_current.signal.channels.first().size();
        const auto sample = resampleSignal(m_current.signal.channels.first(), from, to, m_antiAlias->isChecked());
        auto* layout = qobject_cast<QVBoxLayout*>(m_info->layout());
        while (layout->count()) { auto* item = layout->takeAt(0); delete item->widget(); delete item; }
        layout->addWidget(ui::label(QString("Изменение частоты: %1 → %2 Гц").arg(from, 0, 'f', 0).arg(to)));
        layout->addWidget(ui::label(QString("Было: %1 отсчётов → Стало: %2 отсчётов").arg(before).arg(sample.size())));
        layout->addWidget(ui::label(QString("Отведений: %1 · антиалиасинг: %2")
                                    .arg(m_current.channels.size())
                                    .arg(m_antiAlias->isChecked() ? "вкл" : "выкл"), "muted"));
        m_leadInfo->setText(QString("%1 отведений · исходная запись не изменяется").arg(m_current.channels.size()));
    }

    IRecordRepository* m_repo;
    QSharedPointer<AppState> m_state;
    EcgRecord m_current;
    QComboBox* m_records;
    QLabel *m_sourceFs, *m_leadInfo;
    QFrame* m_info;
    QSpinBox* m_target;
    QVector<RecordSummary> m_summaries;
    QCheckBox *m_antiAlias, *m_skip;
    QGridLayout* m_leads;
    QVector<QCheckBox*> m_leadChecks;
    QButtonGroup* m_tabs;
    QLabel* m_tabInfo;
    QPushButton *m_preview, *m_apply, *m_selectExisting, *m_computeLeads, *m_reconstruct;
    QFutureWatcher<DerivedRunResult>* m_derivedWatcher;
    Hdf5SignalStorage m_storage;
};
