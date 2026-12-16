#pragma once
#include <QtWidgets>
#include "adapters/demo/demo_provider.h"
#include "adapters/storage/json_store.h"
#include "adapters/models/model_runners.h"
#include "analysis/metrics/evaluation_engine.h"
#include "gui/dashboards/dashboards.h"
#include "gui/workstation/workstation.h"
#include "gui/analysis/analysis_view.h"
#include "gui/experiments/comparison_view.h"

class MainWindow : public QMainWindow
{
public:
    MainWindow() {
        setWindowTitle("ELTA Data Studio");
        auto* body = new QWidget;
        auto* h = new QHBoxLayout(body);
        h->setContentsMargins(0, 0, 0, 0);
        m_nav = new QListWidget;
        m_nav->setObjectName("nav");
        m_nav->setFixedWidth(220);
        m_pages = new QStackedWidget;

        m_pages->addWidget(new HomeDashboard(&m_repo));                  // Главная
        m_pages->addWidget(new ProjectsDashboard(&m_repo));              // Проекты
        m_import = new ImportDashboard;                                   // Библиотека записей
        m_pages->addWidget(m_import);
        m_station = new Workstation;                                      // Рабочая станция ЭКГ
        m_station->setRepository(&m_repo);
        m_pages->addWidget(m_station);
        m_pages->addWidget(new LabelsDashboard(&m_labels));               // Диагностические метки
        m_pages->addWidget(new QcDashboard(&m_qc));                       // Контроль качества
        m_experiments = new QWidget;                                      // Эксперименты
        auto* ev = new QVBoxLayout(m_experiments);
        m_comparison = new ComparisonView;
        m_analysis = new AnalysisView;
        auto* tabs = new QTabWidget;
        tabs->addTab(m_comparison, "Сравнение экспериментов");
        tabs->addTab(m_analysis, "ЭКГ-анализ записи");
        ev->addWidget(tabs);
        m_pages->addWidget(m_experiments);
        m_pages->addWidget(new ExportDashboard);                          // Экспорт и интеграция

        for (const auto& item : items()) m_nav->addItem(item);
        connect(m_nav, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
        m_nav->setCurrentRow(0);
        h->addWidget(m_nav);
        h->addWidget(m_pages, 1);
        setCentralWidget(body);
        resize(1440, 900);

        // Load demo records into the workstation pool so the station is usable immediately.
        for (const auto& r : m_repo.records().mid(0, 3)) m_station->openRecord(r);
        m_analysis->setAnalysis(SignalAnalyzer().analyze(m_repo.records().first()));
    }

    int navCount() const { return m_nav->count(); }
    void selectPage(int index) { m_nav->setCurrentRow(index); }
    QWidget* pageAt(int i) const { return m_pages->widget(i); }
    void setScanResult(const ScanResult& r) { m_import->setResult(r); }
    void setComparison(const QVector<MetricsResult>& m, const QVector<AgreementResult>& a) { m_comparison->setResults(m, a); }

    static QStringList items() {
        return {"Главная", "Проекты", "Библиотека записей", "Рабочая станция ЭКГ",
                "Диагностические метки", "Контроль качества", "Эксперименты", "Экспорт и интеграция"};
    }
private:
    QListWidget* m_nav;
    QStackedWidget* m_pages;
    QWidget* m_experiments;
    ImportDashboard* m_import;
    Workstation* m_station;
    ComparisonView* m_comparison;
    AnalysisView* m_analysis;
    DemoRecordRepository m_repo;
    class LabelsStub : public ILabelStore {
    public:
        QVector<ReferenceLabel> labels(const QUuid&) const override { return {}; }
        void save(const QUuid&, const QVector<ReferenceLabel>&) override {}
    } m_labels;
    class QcStub : public IQcStore {
    public:
        QVector<QcReport> reports() const override { return {}; }
        void save(const QcReport&) override {}
    } m_qc;
};
