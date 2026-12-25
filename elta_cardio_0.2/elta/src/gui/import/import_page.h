#pragma once
#include <QtWidgets>
#include <QtConcurrent>
#include "gui/common/ui_kit.h"
#include "gui/common/icons.h"
#include "ports/ports.h"
#include "adapters/scan/scanner.h"
#include "app/app_state.h"
#include "app/import_service.h"
#include <QSet>
#include <algorithm>

class ImportPage : public QWidget
{
public:
    ImportPage(IRecordRepository* repo, QSharedPointer<AppState> state,
               std::function<void(const QString&)> openRecord,
               IImportService* importService = nullptr,
               std::function<void()> onImportFinished = {}, QWidget* parent = nullptr)
        : QWidget(parent), m_repo(repo), m_state(std::move(state)),
          m_openRecord(std::move(openRecord)), m_importService(importService),
          m_onImportFinished(std::move(onImportFinished))
    {
        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(24, 20, 24, 20);
        root->setSpacing(14);

        auto* head = new QHBoxLayout;
        auto* left = new QVBoxLayout;
        left->addWidget(ui::label("Импорт данных", "title"));
        left->addWidget(ui::label("Каталогизация файлов, определение WFDB/MAT-форматов и группировка связанных записей", "muted"));
        head->addLayout(left, 1);
        auto* addFiles = new QPushButton(ico::make(ico::Kind::Add), "Добавить файлы");
        m_scan = new QPushButton(ico::make(ico::Kind::Scan), "Сканировать папку");
        m_scan->setProperty("role", "primary");
        connect(addFiles, &QPushButton::clicked, this, [this] {
            const auto files = QFileDialog::getOpenFileNames(this, "Файлы записей", {}, "*.hea *.mat *.csv *.h5 *.npy");
            if (!files.isEmpty()) {
                m_state->recentTasks.prepend("Добавлено файлов: " + QString::number(files.size()));
                m_status->setText("Файлы добавлены: " + files.join(", "));
            }
        });
        connect(m_scan, &QPushButton::clicked, this, [this] { startScan(); });
        head->addWidget(addFiles);
        head->addWidget(m_scan);
        root->addLayout(head);

        auto* pathCard = ui::card();
        auto* pathRow = new QHBoxLayout;
        m_path = new QLineEdit;
        m_path->setPlaceholderText("Корневая папка датасета");
        auto* browse = new QPushButton("Обзор");
        connect(browse, &QPushButton::clicked, this, [this] {
            const QString dir = QFileDialog::getExistingDirectory(this, "Корневая папка");
            if (!dir.isEmpty()) m_path->setText(dir);
        });
        pathRow->addWidget(m_path, 1);
        pathRow->addWidget(browse);
        ui::cardLayout(pathCard)->addLayout(pathRow);
        ui::cardLayout(pathCard)->addWidget(ui::label("Рекурсивный поиск во вложенных папках: все уровни", "muted"));
        root->addWidget(pathCard);

        auto* stats = new QHBoxLayout;
        stats->setSpacing(12);
        m_files = addKpi(stats, "Файлов");
        m_groups = addKpi(stats, "Групп записей");
        m_unknown = addKpi(stats, "Не распознано");
        root->addLayout(stats);

        auto* chips = new QHBoxLayout;
        const QStringList names{"Все файлы", "Только сигналы", "Только аннотации", "Только заголовки",
                                "Неизвестные форматы", "Неполные группы", "Дубликаты"};
        m_filters = new QButtonGroup(this);
        for (int i = 0; i < names.size(); ++i) {
            auto* b = ui::chip(names[i]);
            b->setChecked(i == 0);
            m_filters->addButton(b, i);
            chips->addWidget(b);
        }
        chips->addStretch();
        root->addLayout(chips);
        connect(m_filters, &QButtonGroup::idClicked, this, &ImportPage::applyFilter);

        m_table = ui::grid({"Запись", "Файлы", "Тип данных", "Состояние"});
        m_table->insertColumn(0);
        m_table->setHorizontalHeaderItem(0, new QTableWidgetItem(""));
        m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
            const QStringList files = m_table->item(row, 1)->data(Qt::UserRole).toStringList();
            for (const auto& f : files) if (f.endsWith(".hea", Qt::CaseInsensitive)) m_openRecord(f);
        });
        root->addWidget(m_table, 1);

        m_status = ui::label("Выберите корневую папку. Исходные файлы не изменяются.", "muted");
        root->addWidget(m_status);
        auto* footer = new QHBoxLayout;
        footer->addWidget(ui::label("Группировка по идентификаторам и связям файлов", "muted"), 1);
        m_delete = new QPushButton(ico::make(ico::Kind::Delete), "Удалить выбранные");
        connect(m_delete, &QPushButton::clicked, this, [this] {
            int n = 0;
            for (int r = 0; r < m_table->rowCount(); ++r)
                if (m_table->item(r, 0) && m_table->item(r, 0)->checkState() == Qt::Checked) {
                    const QString key = m_table->item(r, 1)->text();
                    if (m_repo) m_repo->removeByKey(key);
                    m_state->deletedKeys << key;
                    m_state->importedKeys.removeAll(key);
                    ++n;
                }
            m_state->recentTasks.prepend("Удалено записей из проекта: " + QString::number(n));
            m_status->setText("Удалено записей из проекта: " + QString::number(n) + ". Исходные файлы не изменены.");
        });
        footer->addWidget(m_delete);
        m_import = ui::primary("Импортировать выбранные записи");
        m_import->setEnabled(false);
        connect(m_import, &QPushButton::clicked, this, [this] {
            if (m_state->mode == WorkspaceMode::Integrated && m_importService) {
                startRealImport();
                return;
            }
            int n = 0;
            for (int r = 0; r < m_table->rowCount(); ++r)
                if (m_table->item(r, 0)->checkState() == Qt::Checked) {
                    m_state->importedKeys << m_table->item(r, 1)->text();
                    ++n;
                }
            m_state->recentTasks.prepend("Демо: отмечено записей: " + QString::number(n));
            m_status->setText("Демо-режим: отмечено записей: " + QString::number(n) +
                              ". Для реального импорта переключите «Реальные данные» в верхней панели.");
        });
        footer->addWidget(m_import);
        root->addLayout(footer);

        m_watcher = new QFutureWatcher<ScanResult>(this);
        connect(m_watcher, &QFutureWatcher<ScanResult>::finished, this, [this] {
            m_scan->setEnabled(true);
            if (m_watcher->isCanceled() || m_watcher->future().resultCount() == 0) {
                m_status->setText("Сканирование отменено");
                return;
            }
            m_state->lastScan = m_watcher->result();
            m_state->recentTasks.prepend("Сканирование: " + m_state->rootPath);
            showResult(m_state->lastScan);
        });

        const QString demo = QCoreApplication::applicationDirPath() + "/demo_data";
        if (m_state->rootPath.isEmpty() && QDir(demo).exists()) {
            m_state->rootPath = demo;
            m_path->setText(demo);
            m_state->lastScan = scanDirectory(demo);
            showResult(m_state->lastScan);
        }
    }

    void refresh()
    {
        m_path->setText(m_state->rootPath);
        m_delete->setEnabled(m_state->mode == WorkspaceMode::Demo);
        m_delete->setToolTip(m_state->mode == WorkspaceMode::Demo
                                 ? "Удалить выбранные из демо-проекта"
                                 : "Удаление импортированных записей доступно в рабочей станции");
        if (m_state->mode == WorkspaceMode::Integrated) {
            m_status->setText("Интегрированный режим: выберите корневую папку датасета "
                              "и нажмите «Импортировать выбранные записи» (ECG-IR → HDF5 → PostgreSQL).");
        }
        if (!m_state->lastScan.groups.isEmpty()) showResult(m_state->lastScan);
    }

private:
    void startRealImport()
    {
        QString root = m_path->text().trimmed();
        if (root.isEmpty()) root = m_state->rootPath;
        if (root.isEmpty() || !QDir(root).exists()) {
            QMessageBox::warning(this, "Импорт", "Укажите существующую корневую папку датасета");
            return;
        }
        m_state->rootPath = root;
        ImportRequest request;
        request.datasetRoot = root;
        request.start = 0;
        request.count = 5000;
        QSet<int> ecgIds;
        QStringList wfdbPaths;
        for (int r = 0; r < m_table->rowCount(); ++r) {
            if (!m_table->item(r, 0) || m_table->item(r, 0)->checkState() != Qt::Checked) continue;
            const QStringList files = m_table->item(r, 1)->data(Qt::UserRole).toStringList();
            for (const auto& f : files) {
                if (f.endsWith(".hea", Qt::CaseInsensitive)) {
                    const QString base = QFileInfo(f).completeBaseName();
                    const QString digits = base.left(base.indexOf('_') > 0 ? base.indexOf('_') : base.size());
                    bool ok = false;
                    const int id = digits.toInt(&ok);
                    if (ok) ecgIds.insert(id);
                    wfdbPaths << f.left(f.size() - 4);
                }
            }
        }
        const bool ptbxl = QFile::exists(root + "/ptbxl_database.csv");
        if (ptbxl) {
            request.datasetName = "PTB-XL";
            request.datasetVersion = "1.0.3";
            request.variant = "hr";
            request.ecgIds = ecgIds.values().toVector();
            std::sort(request.ecgIds.begin(), request.ecgIds.end());
        } else {
            request.datasetName = QDir(root).dirName();
            request.datasetVersion = "1.0.0";
            request.wfdbRecords = wfdbPaths;
        }
        if (request.ecgIds.isEmpty() && request.wfdbRecords.isEmpty()) {
            QMessageBox::warning(this, "Импорт", "Не отмечено ни одной записи для импорта");
            return;
        }
        if (auto* service = dynamic_cast<ImportService*>(m_importService)) {
            connect(service, &ImportService::progress, this,
                    [this](int done, int total, const QString& msg) {
                        m_status->setText(QString("Импорт %1/%2: %3").arg(done).arg(total).arg(msg));
                        QCoreApplication::processEvents();
                    }, Qt::UniqueConnection);
        }
        QApplication::setOverrideCursor(Qt::WaitCursor);
        ImportOutcome outcome;
        QString error;
        const bool ok = m_importService->importBatch(request, &outcome, &error);
        QApplication::restoreOverrideCursor();
        m_state->recentTasks.prepend(QString("Импорт %1: %2 записей, ошибок %3")
                                         .arg(request.datasetName).arg(outcome.imported).arg(outcome.failed));
        m_status->setText(ok ? QString("Импортировано в PostgreSQL/HDF5: %1 записей").arg(outcome.imported)
                             : QString("Импорт завершён с ошибками: %1").arg(error));
        if (outcome.failed > 0)
            QMessageBox::warning(this, "Импорт", outcome.errors.mid(0, 5).join("\n"));
        if (m_onImportFinished) m_onImportFinished();
    }

private:
    QLabel* addKpi(QHBoxLayout* row, const QString& caption)
    {
        auto* c = ui::card();
        auto* n = ui::label("0", "number");
        ui::cardLayout(c)->addWidget(n);
        ui::cardLayout(c)->addWidget(ui::label(caption, "muted"));
        row->addWidget(c);
        return n;
    }

    void startScan()
    {
        const QString root = m_path->text().trimmed();
        if (root.isEmpty() || !QDir(root).exists()) {
            QMessageBox::warning(this, "Сканирование", "Укажите существующую корневую папку");
            return;
        }
        m_state->rootPath = root;
        m_status->setText("Сканирование и расчёт SHA-256: " + root);
        m_scan->setEnabled(false);
        m_watcher->setFuture(QtConcurrent::run(scanDirectory, root));
    }

    void showResult(const ScanResult& res)
    {
        m_files->setText(QString::number(res.files));
        int unknown = 0;
        for (const auto& g : res.groups) unknown += g.state == "Неизвестно" ? 1 : 0;
        m_groups->setText(QString::number(res.groups.size() - unknown));
        m_unknown->setText(QString::number(unknown));
        m_table->setRowCount(res.groups.size());
        for (int r = 0; r < res.groups.size(); ++r) {
            const auto& g = res.groups[r];
            auto* check = new QTableWidgetItem;
            check->setCheckState(g.state == "Конфликт" || g.state == "Неизвестно" ? Qt::Unchecked : Qt::Checked);
            m_table->setItem(r, 0, check);
            auto* name = new QTableWidgetItem(g.key);
            name->setData(Qt::UserRole, g.files);
            m_table->setItem(r, 1, name);
            m_table->setItem(r, 2, new QTableWidgetItem(g.files.join(", ")));
            m_table->setItem(r, 3, new QTableWidgetItem(g.type));
            m_table->setItem(r, 4, new QTableWidgetItem(g.state));
        }
        m_import->setEnabled(true);
        m_status->setText("Сканирование завершено. Двойной щелчок по WFDB-записи открывает её в рабочей станции.");
        applyFilter(m_filters->checkedId());
    }

    void applyFilter(int id)
    {
        for (int r = 0; r < m_table->rowCount(); ++r) {
            const QString type = m_table->item(r, 3)->text();
            const bool duplicate = m_state->lastScan.groups.value(r).duplicate;
            bool show = true;
            switch (id) {
            case 1: show = type == "Сигнал отдельно" || type == "Сигнал + аннотации"; break;
            case 2: show = type == "Аннотации отдельно"; break;
            case 3: show = type == "Только заголовок"; break;
            case 4: show = type == "Неизвестный формат"; break;
            case 5: show = type == "Неполная" || m_table->item(r, 4)->text() == "Неполная"; break;
            case 6: show = duplicate; break;
            default: break;
            }
            m_table->setRowHidden(r, !show);
        }
    }

    IRecordRepository* m_repo;
    QSharedPointer<AppState> m_state;
    std::function<void(const QString&)> m_openRecord;
    IImportService* m_importService;
    std::function<void()> m_onImportFinished;
    QLineEdit* m_path;
    QPushButton* m_scan;
    QPushButton *m_import, *m_delete;
    QLabel *m_files, *m_groups, *m_unknown, *m_status;
    QButtonGroup* m_filters;
    QTableWidget* m_table;
    QFutureWatcher<ScanResult>* m_watcher;
};
