#pragma once
#include <QtWidgets>
#include "gui/common/ui_kit.h"
#include "ports/ports.h"
#include "app/app_state.h"
#include "analysis/signal/signal_analyzer.h"

class HomePage : public QWidget
{
public:
    HomePage(IRecordRepository* repo, IQcStore* qc, QSharedPointer<AppState> state,
             std::function<void(int)> navigate, QWidget* parent = nullptr)
        : QWidget(parent), m_repo(repo), m_qc(qc), m_state(std::move(state)), m_navigate(std::move(navigate))
    {
        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(24, 20, 24, 20);
        root->setSpacing(18);

        auto* head = new QHBoxLayout;
        auto* left = new QVBoxLayout;
        left->addWidget(ui::label("Добро пожаловать в ELTA Data Studio", "title"));
        left->addWidget(ui::label("Исследовательская среда для работы с массивами, анализа и подготовки ЭКГ", "muted"));
        head->addLayout(left, 1);
        auto* importBtn = new QPushButton("Импорт данных");
        auto* createBtn = ui::primary("Создать проект");
        connect(importBtn, &QPushButton::clicked, this, [this] { m_navigate(2); });
        connect(createBtn, &QPushButton::clicked, this, [this] {
            bool ok = false;
            const QString name = QInputDialog::getText(this, "Создать проект", "Название проекта:", QLineEdit::Normal, {}, &ok);
            if (!ok || name.trimmed().isEmpty()) return;
            ProjectInfo p;
            p.name = name.trimmed();
            p.description = "Новый исследовательский проект";
            p.records = 0;
            m_state->projects << p;
            m_state->recentTasks.prepend("Создан проект: " + p.name);
            refresh();
        });
        head->addWidget(importBtn);
        head->addWidget(createBtn);
        root->addLayout(head);

        auto* stats = new QHBoxLayout;
        stats->setSpacing(12);
        m_kpis.clear();
        for (const char* caption : {"Проекта", "ЭКГ-записей", "Подключённых датасетов", "Записи требуют проверки"}) {
            auto* c = ui::card();
            auto* number = ui::label("0", "number");
            ui::cardLayout(c)->addWidget(number);
            ui::cardLayout(c)->addWidget(ui::label(QString::fromUtf8(caption), "muted"));
            stats->addWidget(c);
            m_kpis << number;
        }
        root->addLayout(stats);

        root->addWidget(ui::label("Мои проекты", "section"));
        auto* projects = new QHBoxLayout;
        projects->setSpacing(12);
        if (m_state->projects.isEmpty()) {
            m_state->projects << ProjectInfo{"ЭЛТА-Кардио", "Исследовательский проект по ЭКГ", 0, true};
        }
        int summaryCount = 0;
        if (m_repo) {
            QSet<QString> uniqueRecords;
            for (const auto& s : m_repo->summaries()) {
                const QString id = s.sourceRecordId.isEmpty() ? s.sourceRecordKey : s.sourceRecordId;
                uniqueRecords.insert(s.datasetName + "|" + s.datasetVersion + "|" + id);
            }
            summaryCount = uniqueRecords.size();
        }
        for (int i = 0; i < m_state->projects.size(); ++i) {
            const auto& project = m_state->projects[i];
            auto* c = ui::card();
            auto* titleRow = new QHBoxLayout;
            titleRow->addWidget(ui::label(project.name, "section"));
            titleRow->addStretch();
            if (project.active) titleRow->addWidget(ui::badge("Активный", "successBadge"));
            ui::cardLayout(c)->addLayout(titleRow);
            ui::cardLayout(c)->addWidget(ui::label(project.description + "\nЗаписей в хранилище: " +
                                                   QString::number(summaryCount), "muted"));
            auto* actions = new QHBoxLayout;
            auto* open = new QPushButton("Открыть проект");
            auto* station = new QPushButton("Workstation");
            connect(open, &QPushButton::clicked, this, [this] { m_navigate(3); });
            connect(station, &QPushButton::clicked, this, [this] { m_navigate(3); });
            actions->addWidget(open); actions->addWidget(station); actions->addStretch();
            ui::cardLayout(c)->addLayout(actions);
            projects->addWidget(c);
        }
        root->addLayout(projects);

        auto* bottom = new QHBoxLayout;
        bottom->setSpacing(12);
        auto* datasets = ui::card();
        ui::cardLayout(datasets)->addWidget(ui::label("Подключённые датасеты", "section"));
        m_datasets = ui::grid({"Название", "Путь", "Записи", "Сигналы", "Статус"});
        ui::cardLayout(datasets)->addWidget(m_datasets);
        auto* tasks = ui::card();
        ui::cardLayout(tasks)->addWidget(ui::label("Последние задачи и проверки", "section"));
        m_tasks = new QListWidget;
        ui::cardLayout(tasks)->addWidget(m_tasks);
        bottom->addWidget(datasets, 3);
        bottom->addWidget(tasks, 2);
        root->addLayout(bottom);
        refresh();
    }

    void refresh()
    {
        const auto summaries = m_repo ? m_repo->summaries() : QVector<RecordSummary>{};
        const auto datasets = m_repo ? m_repo->datasets() : QVector<DatasetInfo>{};
        const bool integrated = m_state->mode == WorkspaceMode::Integrated;
        int uniqueRecords = 0;
        for (const auto& d : datasets) uniqueRecords += d.recordCount;
        m_kpis[0]->setText(QString::number(m_state->projects.size()));
        m_kpis[1]->setText(QString::number(integrated ? uniqueRecords : summaries.size()));
        m_kpis[2]->setText(QString::number(datasets.size()));
        int issues = 0;
        if (integrated) {
            for (const auto& s : summaries)
                issues += (s.mappingStatus == "UNMAPPED" || s.mappingStatus == "CONFLICT" ||
                           s.mappingStatus == "REVIEW") ? 1 : 0;
        } else if (m_qc) {
            for (const auto& r : m_qc->reports()) issues += r.overallStatus != "PASS" ? 1 : 0;
        }
        m_kpis[3]->setText(QString::number(issues));

        m_datasets->setRowCount(datasets.size());
        for (int row = 0; row < datasets.size(); ++row) {
            const auto& d = datasets[row];
            QString uri = "demo://" + d.name;
            for (const auto& s : summaries)
                if (s.datasetName == d.name && !s.storageUri.isEmpty()) { uri = s.storageUri; break; }
            ui::setRow(m_datasets, row, {d.name, uri, QString::number(d.recordCount),
                                         QString::number(d.signalCount),
                                         integrated ? "Импортирован" : "Демо"});
        }
        m_tasks->clear();
        if (integrated && (m_state->backendStatus == WorkspaceStatus::Error ||
                           m_state->backendStatus == WorkspaceStatus::Disconnected))
            m_tasks->addItem("Нет связи с хранилищем: " + m_state->backendError);
        if (integrated && m_state->missingHdf5Files > 0)
            m_tasks->addItem(QString("Отсутствует HDF5-файлов: %1 (проверьте хранилище)")
                                 .arg(m_state->missingHdf5Files));
        if (integrated && m_state->backendStatus == WorkspaceStatus::Empty)
            m_tasks->addItem("Каталог пуст — импортируйте записи в разделе «Библиотека записей»");
        if (m_state->recentTasks.isEmpty() && m_tasks->count() == 0)
            m_tasks->addItem("Задач пока нет — запустите сканирование в разделе «Библиотека записей»");
        else
            m_tasks->addItems(m_state->recentTasks);
    }
private:
    IRecordRepository* m_repo;
    IQcStore* m_qc;
    QSharedPointer<AppState> m_state;
    std::function<void(int)> m_navigate;
    QVector<QLabel*> m_kpis;
    QTableWidget* m_datasets;
    QListWidget* m_tasks;
};
