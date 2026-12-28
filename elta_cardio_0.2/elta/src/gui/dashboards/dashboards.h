#pragma once
#include <QtWidgets>
#include <QtConcurrent>
#include "ports/ports.h"
#include "adapters/scan/scanner.h"
#include "gui/common/charts.h"
#include "gui/common/ui_kit.h"
#include "analysis/qc/qc_engine.h"
#include "analysis/signal/signal_analyzer.h"

class Dashboard : public QWidget
{
public:
    explicit Dashboard(const QString& title) {
        auto* v = new QVBoxLayout(this);
        m_layout = v;
        v->setContentsMargins(16, 16, 16, 16);
        m_title = new QLabel(title);
        m_title->setObjectName("dashTitle");
        m_title->setStyleSheet("font-size:18pt; font-weight:600; color:#303B45;");
        v->addWidget(m_title);
    }
    QString title() const { return m_title->text(); }
protected:
    QLabel* m_title = nullptr;
    QVBoxLayout* m_layout = nullptr;
};

class HomeDashboard : public Dashboard
{
public:
    explicit HomeDashboard(IRecordRepository* repo) : Dashboard("Добро пожаловать в ELTA Data Studio"), m_repo(repo) {
        auto* stats = new QHBoxLayout;
        m_kpi = new QLabel("0");
        m_kpi->setObjectName("kpiRecords");
        m_kpi->setStyleSheet("font-size:22pt; font-weight:700; color:#087FC4;");
        stats->addWidget(m_kpi);
        stats->addWidget(new QLabel("ЭКГ-записей в проекте"));
        m_layout->addLayout(stats);
        m_hr = new Histogram;
        m_hrLabel = new QLabel("Распределение ЧСС");
        m_layout->addWidget(m_hrLabel);
        m_layout->addWidget(m_hr);
        refresh();
    }
    void refresh() {
        const auto records = m_repo ? m_repo->records() : QVector<EcgRecord>{};
        m_kpi->setText(QString::number(records.size()));
        QVector<double> hr;
        SignalAnalyzer analyzer;
        for (const auto& r : records) {
            const double value = analyzer.analyze(r).meanHr;
            if (value > 0.0) hr << value;
        }
        m_hr->setValues(hr, 8);
        m_hrLabel->setText(hr.isEmpty() ? "Распределение ЧСС: нет данных анализа" : "Распределение ЧСС");
    }
private:
    IRecordRepository* m_repo;
    QLabel* m_kpi;
    QLabel* m_hrLabel;
    Histogram* m_hr;
};

class ImportDashboard : public Dashboard
{
public:
    ImportDashboard() : Dashboard("Импорт данных") {
        auto* bar = new QHBoxLayout;
        auto* scan = new QPushButton("Сканировать папку");
        scan->setObjectName("scanButton");
        bar->addWidget(scan);
        bar->addStretch();
        m_layout->addLayout(bar);
        m_table = new QTableWidget(0, 4);
        m_table->setHorizontalHeaderLabels({"Запись", "Файлы", "Тип данных", "Состояние"});
        m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        m_layout->addWidget(m_table);
        auto* watcher = new QFutureWatcher<ScanResult>(this);
        connect(scan, &QPushButton::clicked, this, [this, watcher] {
            const QString root = QFileDialog::getExistingDirectory(this, "Корневая папка датасета");
            if (!root.isEmpty()) watcher->setFuture(QtConcurrent::run(scanDirectory, root));
        });
        connect(watcher, &QFutureWatcher<ScanResult>::finished, this, [this, watcher] {
            if (!watcher->isCanceled() && watcher->future().resultCount() > 0)
                setResult(watcher->result());
        });
    }
    void setResult(const ScanResult& result) {
        m_groups = result.groups;
        m_table->setRowCount(m_groups.size());
        for (int i = 0; i < m_groups.size(); ++i) {
            const auto& g = m_groups[i];
            const QString cells[]{g.key, g.files.join(", "), g.type, g.state};
            for (int c = 0; c < 4; ++c) m_table->setItem(i, c, new QTableWidgetItem(cells[c]));
        }
        applyFilter(0);
    }
    void applyFilter(int index) {
        for (int r = 0; r < m_table->rowCount(); ++r) {
            const QString state = m_table->item(r, 3)->text();
            bool show = index == 0 || (index == 1 && state == "Конфликт");
            m_table->setRowHidden(r, !show);
        }
    }
    int visibleRows() const {
        int n = 0;
        for (int r = 0; r < m_table->rowCount(); ++r) n += !m_table->isRowHidden(r);
        return n;
    }
private:
    QTableWidget* m_table;
    QVector<ScanGroup> m_groups;
};

class ProjectsDashboard : public Dashboard
{
public:
    ProjectsDashboard(IRecordRepository* repo) : Dashboard("Проекты"), m_repo(repo) {
        m_chart = new BarChart;
        layout()->addWidget(m_chart);
        refresh();
    }
    void refresh() {
        QHash<QString, int> counts;
        if (m_repo) for (const auto& r : m_repo->records()) counts[r.datasetId]++;
        QVector<double> values;
        QStringList labels;
        for (auto it = counts.cbegin(); it != counts.cend(); ++it) { values << it.value(); labels << it.key(); }
        m_chart->setValues(values, labels);
    }
private:
    IRecordRepository* m_repo;
    BarChart* m_chart;
};

class LabelsDashboard : public Dashboard
{
public:
    LabelsDashboard(ILabelStore* store) : Dashboard("Диагностические метки"), m_store(store) {
        m_chart = new BarChart;
        layout()->addWidget(m_chart);
        refresh();
    }
    void refresh() {
        QVector<double> values(6, 0);
        const QStringList names{"POSITIVE", "NEGATIVE", "UNKNOWN", "UNMAPPED", "REVIEW_REQUIRED", "CONFIRMED"};
        if (m_store) {
            for (const auto& l : m_store->labels(QUuid())) {
                const int i = int(l.status);
                if (i >= 0 && i < values.size()) values[i] += 1.0;
            }
        }
        m_chart->setValues(values, names);
    }
private:
    ILabelStore* m_store;
    BarChart* m_chart;
};

class QcDashboard : public Dashboard
{
public:
    explicit QcDashboard(IQcStore* store) : Dashboard("Контроль качества"), m_store(store) {
        m_heatmap = new HeatmapRow;
        layout()->addWidget(m_heatmap);
        m_table = ui::grid({"Запись", "Результат", "Правила PASS / WARN / ERR"});
        layout()->addWidget(m_table);
        refresh();
    }
    void refresh() {
        const auto reports = m_store ? m_store->reports() : QVector<QcReport>{};
        QVector<double> values{0, 0, 0};
        for (const auto& r : reports) values[r.overallStatus == "ERROR" ? 2 : r.overallStatus == "WARNING" ? 1 : 0] += 1.0;
        m_heatmap->setValues(values, {"PASS", "WARNING", "ERROR"});
        m_table->setRowCount(reports.size());
        for (int i = 0; i < reports.size(); ++i) {
            const auto& r = reports[i];
            int pass = 0, warn = 0, err = 0;
            for (const auto& c : r.results) {
                if (c.status == "PASS") ++pass;
                else if (c.status == "WARNING") ++warn;
                else ++err;
            }
            ui::setRow(m_table, i, {r.recordId.toString(QUuid::WithoutBraces).left(8),
                                    r.overallStatus,
                                    QString("%1 / %2 / %3").arg(pass).arg(warn).arg(err)});
        }
    }
private:
    IQcStore* m_store;
    HeatmapRow* m_heatmap;
    QTableWidget* m_table;
};

class ExportDashboard : public Dashboard
{
public:
    ExportDashboard() : Dashboard("Экспорт и интеграция") {
        auto* list = new QListWidget;
        list->addItems({"HDF5", "WFDB", "NPY/NPZ", "CSV/TSV", "Parquet", "JSON"});
        layout()->addWidget(list);
    }
};
