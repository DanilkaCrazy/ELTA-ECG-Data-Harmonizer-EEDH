#pragma once
#include <QtWidgets>
#include "gui/common/ui_kit.h"
#include "gui/common/icons.h"
#include "app/app_state.h"
#include "analysis/labels/label_engine.h"
#include "adapters/wfdb/annotation_reader.h"

class LabelEditorPage : public QWidget
{
public:
    explicit LabelEditorPage(QSharedPointer<AppState> state, QWidget* parent = nullptr)
        : QWidget(parent), m_state(std::move(state))
    {
        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(24, 20, 24, 20);
        root->setSpacing(14);
        auto* head = new QHBoxLayout;
        auto* left = new QVBoxLayout;
        left->addWidget(ui::label("Редактор диагностических меток", "title"));
        left->addWidget(ui::label("Унификация исходных меток датасетов, SNOMED CT, SCP-ECG и классов ELTA", "muted"));
        head->addLayout(left, 1);
        auto* addRule = new QPushButton(ico::make(ico::Kind::Add), "Добавить правило");
        m_confirm = ui::primary("Подтвердить соответствие");
        connect(addRule, &QPushButton::clicked, this, [this] {
            bool ok = false;
            const QString source = QInputDialog::getText(this, "Правило", "Исходный код:", QLineEdit::Normal, {}, &ok);
            if (!ok || source.isEmpty()) return;
            const QString target = QInputDialog::getText(this, "Правило", "Канонический класс ELTA:", QLineEdit::Normal, {}, &ok);
            if (!ok || target.isEmpty()) return;
            m_state->mappingRules.insert(source, target);
            m_state->recentTasks.prepend("Добавлено правило: " + source + " → " + target);
            refresh();
        });
        connect(m_confirm, &QPushButton::clicked, this, [this] {
            const int row = m_table->currentRow();
            if (row < 0 || row >= m_state->labels.size()) return;
            auto& label = m_state->labels[row];
            label.status = LabelStatus::Confirmed;
            m_state->labelHistory << LabelAuditEntry{label.sourceCode, label.status, "researcher",
                                                     "Подтверждено в редакторе", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)};
            m_state->recentTasks.prepend("Подтверждено соответствие: " + label.sourceCode);
            refresh();
        });
        head->addWidget(addRule);
        head->addWidget(m_confirm);
        root->addLayout(head);

        auto* tabs = new QHBoxLayout;
        m_tabs = new QButtonGroup(this);
        const QStringList tabNames{"Все метки", "SNOMED CT", "SCP-ECG", "Классы ELTA", "UNMAPPED", "UNKNOWN"};
        for (int i = 0; i < tabNames.size(); ++i) {
            auto* chip = ui::chip(tabNames[i]);
            chip->setChecked(i == 0);
            m_tabs->addButton(chip, i);
            tabs->addWidget(chip);
        }
        connect(m_tabs, &QButtonGroup::idClicked, this, &LabelEditorPage::applyFilter);
        root->addLayout(tabs);

        auto* cards = new QHBoxLayout;
        cards->setSpacing(12);
        m_original = ui::card();
        m_normalized = ui::card();
        cards->addWidget(m_original, 1);
        cards->addWidget(m_normalized, 1);
        root->addLayout(cards);

        m_table = ui::grid({"Исходный код", "Стандарт", "Нормализованный класс ELTA", "Статус"});
        connect(m_table, &QTableWidget::currentCellChanged, this, [this](int row, int) { showLabel(row); });
        root->addWidget(m_table, 1);
        refresh();
    }

    void refresh()
    {
        importFromScan();
        m_table->setRowCount(m_state->labels.size());
        for (int i = 0; i < m_state->labels.size(); ++i) {
            const auto& l = m_state->labels[i];
            ui::setRow(m_table, i, {l.sourceCode, l.sourceSystem,
                                    l.canonicalConcept.isEmpty() ? "—" : l.canonicalConcept,
                                    statusText(l.status)});
        }
        if (m_table->rowCount() > 0 && m_table->currentRow() < 0)
            m_table->setCurrentCell(0, 0);
        else
            showLabel(m_table->currentRow());
        applyFilter(m_tabs->checkedId());
    }

    void applyFilter(int id)
    {
        for (int r = 0; r < m_table->rowCount(); ++r) {
            const auto& l = m_state->labels[r];
            bool show = true;
            switch (id) {
            case 1: show = l.sourceSystem == "SNOMED CT"; break;
            case 2: show = l.sourceSystem == "SCP-ECG"; break;
            case 3: show = !l.canonicalConcept.isEmpty(); break;
            case 4: show = l.status == LabelStatus::Unmapped; break;
            case 5: show = l.status == LabelStatus::Unknown; break;
            default: break;
            }
            m_table->setRowHidden(r, !show);
        }
    }

private:
    static QString statusText(LabelStatus s)
    {
        switch (s) {
        case LabelStatus::Positive: return "POSITIVE";
        case LabelStatus::Negative: return "NEGATIVE";
        case LabelStatus::Unknown: return "UNKNOWN";
        case LabelStatus::Unmapped: return "UNMAPPED";
        case LabelStatus::ReviewRequired: return "REVIEW_REQUIRED";
        case LabelStatus::Confirmed: return "CONFIRMED";
        }
        return "UNKNOWN";
    }

    void importFromScan()
    {
        if (!m_state->labels.isEmpty()) return;
        LabelEngine engine;
        QVector<WfdbAnnotation> annotations;
        for (const auto& g : m_state->lastScan.groups)
            for (const auto& f : g.files)
                if (f.endsWith(".atr", Qt::CaseInsensitive) || f.endsWith(".qrs", Qt::CaseInsensitive))
                    annotations << readWfdbAnnotations(f);
        if (annotations.isEmpty()) return;
        m_state->labels = engine.importAnnotations(annotations);
        m_state->labelHistory = engine.history();
    }

    void showLabel(int row)
    {
        auto clear = [](QFrame* f) {
            auto* l = qobject_cast<QVBoxLayout*>(f->layout());
            while (l->count()) { auto* item = l->takeAt(0); delete item->widget(); delete item; }
            return l;
        };
        auto* ol = clear(m_original);
        auto* nl = clear(m_normalized);
        ol->addWidget(ui::label("Исходная метка", "section"));
        nl->addWidget(ui::label("Нормализованная метка", "section"));
        if (row < 0 || row >= m_state->labels.size()) {
            ol->addWidget(ui::label("Метка не выбрана", "muted"));
            nl->addWidget(ui::label("Метка не выбрана", "muted"));
            return;
        }
        const auto& l = m_state->labels[row];
        ol->addWidget(ui::label("Система: " + l.sourceSystem));
        ol->addWidget(ui::label("Код: " + l.sourceCode, "number"));
        ol->addWidget(ui::label("Исходная метка сохраняется и не перезаписывается нормализованной", "muted"));
        const QString canonical = m_state->mappingRules.value(l.sourceCode, l.canonicalConcept);
        nl->addWidget(ui::label(canonical.isEmpty() ? "Не сопоставлено" : canonical, "number"));
        nl->addWidget(ui::label("Версия правила v2.4 · Онтология ELTA", "muted"));
        nl->addWidget(ui::label("Дата: " + QDateTime::currentDateTimeUtc().toString(Qt::ISODate), "muted"));
        nl->addWidget(ui::label("Состояние: " + statusText(l.status), "muted"));
    }

    QSharedPointer<AppState> m_state;
    QButtonGroup* m_tabs;
    QTableWidget* m_table;
    QFrame *m_original, *m_normalized;
    QPushButton* m_confirm;
};
