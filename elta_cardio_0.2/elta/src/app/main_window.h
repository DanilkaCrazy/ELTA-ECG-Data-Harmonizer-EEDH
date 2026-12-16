#pragma once
#include <QtWidgets>
#include "adapters/demo/demo_provider.h"
#include "adapters/storage/json_store.h"
#include "adapters/models/model_runners.h"
#include "analysis/metrics/evaluation_engine.h"
#include "app/app_state.h"
#include "gui/dashboards/dashboards.h"
#include "gui/dashboards/home_page.h"
#include "gui/import/import_page.h"
#include "gui/workstation/workstation_page.h"
#include "gui/processing/signal_processing_page.h"
#include "gui/labels/label_editor_page.h"
#include "gui/analysis/analysis_view.h"
#include "gui/experiments/comparison_view.h"

class MainWindow : public QMainWindow
{
public:
    MainWindow() : m_state(QSharedPointer<AppState>::create())
    {
        setWindowTitle("ELTA Data Studio");
        auto* body = new QWidget;
        auto* h = new QHBoxLayout(body);
        h->setContentsMargins(0, 0, 0, 0);
        m_nav = new QListWidget;
        m_nav->setObjectName("nav");
        m_nav->setFixedWidth(210);
        m_pages = new QStackedWidget;

        auto toPage = [this](int index) { m_nav->setCurrentRow(index); };
        m_home = new HomePage(&m_repo, nullptr, m_state, toPage);
        m_pages->addWidget(m_home);
        m_pages->addWidget(new ProjectsDashboard(&m_repo));
        m_import = new ImportPage(m_state, [this, toPage](const QString& path) {
            m_station->openPath(path);
            toPage(3);
        });
        m_pages->addWidget(m_import);
        m_station = new WorkstationPage(&m_repo, m_state);
        m_pages->addWidget(m_station);
        m_processing = new SignalProcessingPage(&m_repo, m_state);
        m_pages->addWidget(m_processing);
        m_labels = new LabelEditorPage(m_state);
        m_pages->addWidget(m_labels);
        m_pages->addWidget(new QcDashboard(nullptr));

        auto* experiments = new QWidget;
        auto* ev = new QVBoxLayout(experiments);
        m_comparison = new ComparisonView;
        m_analysis = new AnalysisView;
        auto* tabs = new QTabWidget;
        tabs->addTab(m_comparison, "Сравнение экспериментов");
        tabs->addTab(m_analysis, "ЭКГ-анализ записи");
        ev->addWidget(tabs);
        m_pages->addWidget(experiments);
        m_pages->addWidget(new ExportDashboard);

        for (const auto& item : items()) m_nav->addItem(item);
        connect(m_nav, &QListWidget::currentRowChanged, this, [this](int row) {
            m_pages->setCurrentIndex(row);
            refreshPage(row);
        });
        m_nav->setCurrentRow(0);
        h->addWidget(m_nav);
        h->addWidget(m_pages, 1);
        setCentralWidget(body);
        resize(1440, 900);

        m_analysis->setAnalysis(SignalAnalyzer().analyze(m_repo.records().first()));
    }

    int navCount() const { return m_nav->count(); }
    void selectPage(int index) { m_nav->setCurrentRow(index); }
    QWidget* pageAt(int i) const { return m_pages->widget(i); }
    void setScanResult(const ScanResult& r) { m_state->lastScan = r; m_import->refresh(); }
    void setComparison(const QVector<MetricsResult>& m, const QVector<AgreementResult>& a) { m_comparison->setResults(m, a); }

    static QStringList items() {
        return {"Главная", "Проекты", "Библиотека записей", "Рабочая станция ЭКГ",
                "Сигнальная обработка", "Диагностические метки", "Контроль качества",
                "Эксперименты", "Экспорт и интеграция"};
    }
private:
    void refreshPage(int row)
    {
        switch (row) {
        case 0: m_home->refresh(); break;
        case 2: m_import->refresh(); break;
        case 3: m_station->refresh(); break;
        case 4: m_processing->refresh(); break;
        case 5: m_labels->refresh(); break;
        default: break;
        }
    }

    QSharedPointer<AppState> m_state;
    DemoRecordRepository m_repo;
    HomePage* m_home;
    QListWidget* m_nav;
    QStackedWidget* m_pages;
    ImportPage* m_import;
    WorkstationPage* m_station;
    SignalProcessingPage* m_processing;
    LabelEditorPage* m_labels;
    ComparisonView* m_comparison;
    AnalysisView* m_analysis;
};
