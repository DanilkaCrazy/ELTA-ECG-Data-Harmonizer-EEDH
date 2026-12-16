#pragma once
#include <QtWidgets>
#include "gui/common/ui_kit.h"
#include "ports/ports.h"
#include "app/app_state.h"
#include "analysis/signal/resampler.h"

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
        left->addWidget(ui::label("Signal Processing Panel", "title"));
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
        for (const auto& name : {"Частота", "Отведения", "Фильтры", "Амплитуда", "Нормализация", "Сегментации", "Контроль"})
            tabs->addWidget(ui::chip(name));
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
        m_preview = new QPushButton("Предварительный просмотр");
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
        ll->addWidget(new QPushButton("Выбрать существующие отведения"));
        ll->addWidget(new QPushButton("Вычислить допустимые отведения"));
        ll->addWidget(new QPushButton("Реконструировать отсутствующие отведения моделью"));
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
        connect(m_apply, &QPushButton::clicked, this, [this] {
            if (m_current.signal.channels.isEmpty()) return;
            EcgRecord derived = m_current;
            derived.id = QUuid::createUuid();
            derived.sourceKey = m_current.sourceKey + "_resampled";
            const double target = m_target->value();
            for (auto& ch : derived.signal.channels)
                ch = resampleSignal(ch, m_current.signal.nativeFs, target, m_antiAlias->isChecked());
            derived.signal.nativeFs = target;
            m_state->derivedSignals.insert(derived.sourceKey, derived);
            m_state->processingLog.insert(derived.sourceKey, target);
            m_state->recentTasks.prepend("Ресемплинг: " + m_current.sourceKey + " → " + QString::number(target) + " Гц");
            QMessageBox::information(this, "Обработка", "Создана версия " + derived.sourceKey + ". Оригинал не изменён.");
        });
        reload();
    }

    void refresh() { reload(); }

private:
    void reload()
    {
        const auto records = m_repo ? m_repo->records() : QVector<EcgRecord>{};
        m_records->clear();
        m_available = records;
        for (const auto& r : records) m_records->addItem(r.sourceKey);
        if (!records.isEmpty()) updateSource(0);
    }

    void updateSource(int index)
    {
        if (index < 0 || index >= m_records->count()) return;
        m_current = m_available.value(index);
        m_sourceFs->setText(QString::number(m_current.signal.nativeFs, 'f', 0) + " Гц");
        m_target->setValue(int(std::min(m_current.signal.nativeFs / 2.0, 250.0)));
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
    QVector<EcgRecord> m_available;
    QCheckBox *m_antiAlias, *m_skip;
    QGridLayout* m_leads;
    QVector<QCheckBox*> m_leadChecks;
    QPushButton *m_preview, *m_apply;
};
