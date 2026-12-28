#pragma once
#include <QtWidgets>
#include "adapters/demo/demo_provider.h"
#include "adapters/postgres/real_record_repository.h"
#include "app/import_service.h"
#include "app/workspace_repository.h"
#include "app/qc_service.h"
#include "adapters/storage/hdf5_signal_storage.h"
#include "adapters/storage/json_store.h"
#include "adapters/models/model_runners.h"
#include "analysis/metrics/evaluation_engine.h"
#include "app/app_state.h"
#include "gui/common/icons.h"
#include "gui/common/i18n.h"
#include "gui/dashboards/dashboards.h"
#include "gui/dashboards/home_page.h"
#include "gui/import/import_page.h"
#include "gui/workstation/workstation_page.h"
#include "gui/processing/signal_processing_page.h"
#include "gui/labels/label_editor_page.h"
#include "gui/profiles/profile_page.h"
#include "gui/analysis/analysis_view.h"
#include "gui/experiments/comparison_view.h"

class MainWindow : public QMainWindow
{
public:
    MainWindow()
        : m_state(QSharedPointer<AppState>::create()),
          m_workspaceRepo(&m_demoRepo, &m_realRepo, m_state)
    {
        setWindowTitle("ELTA Data Studio");
        QSettings settings("ELTA", "DataStudio");
        m_state->darkTheme = settings.value("theme", false).toBool();
        m_state->language = settings.value("language", 0).toInt();
        applyTheme(m_state->darkTheme);
        I18n::instance().setLang(m_state->language == 1 ? I18n::Lang::En : I18n::Lang::Ru);

        auto* central = new QWidget;
        auto* outer = new QVBoxLayout(central);
        outer->setContentsMargins(0, 0, 0, 0);
        outer->setSpacing(0);

        auto* bar = new QWidget;
        bar->setObjectName("topBar");
        auto* barLayout = new QHBoxLayout(bar);
        barLayout->setContentsMargins(14, 8, 14, 8);
        auto* appTitle = new QLabel("ELTA Data Studio");
        appTitle->setObjectName("appTitle");
        barLayout->addWidget(appTitle);
        barLayout->addStretch();
        m_profileBtn = new QPushButton(ico::make(ico::Kind::Profiles), "Профили");
        connect(m_profileBtn, &QPushButton::clicked, this, [this] { selectPage(9); });
        m_themeBtn = new QPushButton(ico::make(ico::Kind::Theme), m_state->darkTheme ? "Тёмная тема" : "Светлая тема");
        connect(m_themeBtn, &QPushButton::clicked, this, [this] {
            m_state->darkTheme = !m_state->darkTheme;
            applyTheme(m_state->darkTheme);
            m_themeBtn->setText(m_state->darkTheme ? "Тёмная тема" : "Светлая тема");
            QSettings s("ELTA", "DataStudio");
            s.setValue("theme", m_state->darkTheme);
        });
        m_lang = new QComboBox;
        m_lang->addItems({"Русский", "English"});
        m_lang->setCurrentIndex(m_state->language);
        connect(m_lang, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
            m_state->language = index;
            I18n::instance().setLang(index == 1 ? I18n::Lang::En : I18n::Lang::Ru);
            QSettings s("ELTA", "DataStudio");
            s.setValue("language", index);
        });
        m_mode = new QComboBox;
        m_mode->addItems({"Демо-данные", "Реальные данные"});
        const int savedMode = settings.value("workspaceMode", 0).toInt();
        m_mode->setCurrentIndex(savedMode == 1 ? 1 : 0);
        m_state->mode = savedMode == 1 ? WorkspaceMode::Integrated : WorkspaceMode::Demo;
        connect(m_mode, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                [this](int index) { setWorkspaceMode(index == 1 ? WorkspaceMode::Integrated
                                                                : WorkspaceMode::Demo); });
        barLayout->addWidget(m_mode);
        barLayout->addWidget(m_profileBtn);
        barLayout->addWidget(m_themeBtn);
        barLayout->addWidget(new QLabel("Язык:"));
        barLayout->addWidget(m_lang);
        outer->addWidget(bar);

        auto* body = new QWidget;
        auto* h = new QHBoxLayout(body);
        h->setContentsMargins(0, 0, 0, 0);
        m_nav = new QListWidget;
        m_nav->setObjectName("nav");
        m_nav->setFixedWidth(224);
        m_nav->setIconSize(QSize(20, 20));
        m_pages = new QStackedWidget;

        auto toPage = [this](int index) { selectPage(index); };
        m_qcService.bind(&m_workspaceRepo, &m_signalStorage,
                         m_state->mode == WorkspaceMode::Integrated);
        m_home = new HomePage(&m_workspaceRepo, &m_qcService, m_state, toPage);
        m_pages->addWidget(m_home);
        m_pages->addWidget(new ProjectsDashboard(&m_workspaceRepo));
        m_import = new ImportPage(&m_workspaceRepo, m_state, [this, toPage](const QString& keyOrPath) {
            m_station->openPath(keyOrPath);
            toPage(3);
        }, &m_importService, [this] {
            m_home->refresh();
            m_station->refresh();
            m_processing->refresh();
            m_qcService.runCurrent(25);
            m_qcDashboard->refresh();
            m_home->refresh();
        });
        m_pages->addWidget(m_import);
        m_station = new WorkstationPage(&m_workspaceRepo, m_state, toPage);
        m_pages->addWidget(m_station);
        m_processing = new SignalProcessingPage(&m_workspaceRepo, m_state);
        m_pages->addWidget(m_processing);
        m_labels = new LabelEditorPage(m_state);
        m_pages->addWidget(m_labels);
        m_qcDashboard = new QcDashboard(&m_qcService);
        m_pages->addWidget(m_qcDashboard);
        m_pages->addWidget(createExperimentsPage());
        m_pages->addWidget(new ExportDashboard);
        m_profiles = new ProfilePage(m_state, toPage);
        m_pages->addWidget(m_profiles);

        const QVector<ico::Kind> icons{ico::Kind::Home, ico::Kind::Projects, ico::Kind::Library,
                                       ico::Kind::Station, ico::Kind::Processing, ico::Kind::Labels,
                                       ico::Kind::Qc, ico::Kind::Experiments, ico::Kind::Export,
                                       ico::Kind::Profiles};
        for (int i = 0; i < items().size(); ++i) {
            auto* item = new QListWidgetItem(ico::make(icons.value(i, ico::Kind::Home)), items()[i]);
            m_nav->addItem(item);
        }
        connect(m_nav, &QListWidget::currentRowChanged, this, [this](int row) {
            m_pages->setCurrentIndex(row);
            refreshPage(row);
        });
        h->addWidget(m_nav);
        h->addWidget(m_pages, 1);
        outer->addWidget(body, 1);
        setCentralWidget(central);
        resize(1500, 920);
        setMinimumSize(1180, 720);
        selectPage(0);
        const auto demoRecords = m_demoRepo.records();
        if (!demoRecords.isEmpty())
            m_analysis->setAnalysis(SignalAnalyzer().analyze(demoRecords.first()));
        if (m_state->mode == WorkspaceMode::Integrated) {
            QString err;
            int missingHdf5 = 0;
            const auto status = m_workspaceRepo.checkStatus(&err, &missingHdf5);
            m_state->missingHdf5Files = missingHdf5;
            if (status == WorkspaceStatus::Error || status == WorkspaceStatus::Disconnected) {
                m_state->backendStatus = WorkspaceStatus::Error;
                m_state->backendError = err;
                m_state->mode = WorkspaceMode::Demo;
                m_mode->setCurrentIndex(0);
                QSettings s("ELTA", "DataStudio");
                s.setValue("workspaceMode", 0);
                statusBar()->showMessage("Реальный контур недоступен, включён демо-режим: " + err, 12000);
                m_state->recentTasks.prepend("Ошибка подключения к PostgreSQL/HDF5: " + err);
            } else {
                m_state->backendStatus = status;
                if (status == WorkspaceStatus::Empty)
                    statusBar()->showMessage("Реальный каталог пуст — импортируйте записи", 8000);
                else if (missingHdf5 > 0)
                    statusBar()->showMessage(QString("Внимание: отсутствует HDF5-файлов: %1").arg(missingHdf5), 10000);
            }
        }
    }

    int navCount() const { return m_nav->count(); }
    void selectPage(int index) { m_nav->setCurrentRow(index); }
    QWidget* pageAt(int i) const { return m_pages->widget(i); }
    void setWorkspaceMode(WorkspaceMode mode)
    {
        QString err;
        if (mode == WorkspaceMode::Integrated) {
            int missingHdf5 = 0;
            const auto status = m_workspaceRepo.checkStatus(&err, &missingHdf5);
            m_state->missingHdf5Files = missingHdf5;
            if (status == WorkspaceStatus::Error || status == WorkspaceStatus::Disconnected) {
                m_state->backendStatus = WorkspaceStatus::Error;
                m_state->backendError = err;
                m_mode->setCurrentIndex(0);
                statusBar()->showMessage("Контур PostgreSQL/HDF5 недоступен: " + err, 12000);
                m_state->recentTasks.prepend("Ошибка подключения: " + err);
                m_home->refresh();
                return;
            }
            m_state->backendStatus = status;
            if (status == WorkspaceStatus::Empty)
                statusBar()->showMessage("Реальный каталог пуст — выполните импорт записей", 8000);
            else if (missingHdf5 > 0)
                statusBar()->showMessage(QString("Внимание: отсутствует HDF5-файлов: %1").arg(missingHdf5), 10000);
        } else {
            m_state->backendStatus = WorkspaceStatus::Connected;
        }
        m_state->mode = mode;
        m_state->backendError.clear();
        m_qcService.bind(&m_workspaceRepo, &m_signalStorage, mode == WorkspaceMode::Integrated);
        QSettings s("ELTA", "DataStudio");
        s.setValue("workspaceMode", mode == WorkspaceMode::Integrated ? 1 : 0);
        m_import->refresh();
        m_station->setDefaultAllLeads(mode == WorkspaceMode::Integrated);
        m_station->refresh();
        m_processing->refresh();
        m_home->refresh();
        refreshPage(m_nav->currentRow());
    }
    void setScanResult(const ScanResult& r) { m_state->lastScan = r; m_import->refresh(); }
    void setComparison(const QVector<MetricsResult>& m, const QVector<AgreementResult>& a) { m_comparison->setResults(m, a); }

    static QStringList items() {
        return {"Главная", "Проекты", "Библиотека записей", "Рабочая станция ЭКГ",
                "Сигнальная обработка", "Диагностические метки", "Контроль качества",
                "Эксперименты", "Экспорт и интеграция", "Профили"};
    }
private:
    QWidget* createExperimentsPage()
    {
        auto* page = new QWidget;
        auto* ev = new QVBoxLayout(page);
        m_comparison = new ComparisonView;
        m_analysis = new AnalysisView;
        auto* tabs = new QTabWidget;
        tabs->addTab(m_comparison, "Сравнение экспериментов");
        tabs->addTab(m_analysis, "ЭКГ-анализ записи");
        ev->addWidget(tabs);
        return page;
    }

    void applyTheme(bool dark)
    {
        QFile f(dark ? ":/theme_dark.qss" : ":/theme_light.qss");
        if (f.open(QIODevice::ReadOnly)) qApp->setStyleSheet(QString::fromUtf8(f.readAll()));
    }

    void refreshPage(int row)
    {
        switch (row) {
        case 0: m_home->refresh(); break;
        case 2: m_import->refresh(); break;
        case 3: m_station->refresh(); break;
        case 4: m_processing->refresh(); break;
        case 5: m_labels->refresh(); break;
        case 6: m_qcService.runCurrent(25); m_qcDashboard->refresh(); break;
        case 9: m_profiles->refresh(); break;
        default: break;
        }
    }

    QSharedPointer<AppState> m_state;
    DemoRecordRepository m_demoRepo;
    RealRecordRepository m_realRepo;
    WorkspaceRepository m_workspaceRepo;
    ImportService m_importService;
    Hdf5SignalStorage m_signalStorage;
    QcService m_qcService;
    HomePage* m_home;
    QListWidget* m_nav;
    QStackedWidget* m_pages;
    ImportPage* m_import;
    WorkstationPage* m_station;
    SignalProcessingPage* m_processing;
    LabelEditorPage* m_labels;
    ProfilePage* m_profiles;
    QcDashboard* m_qcDashboard;
    ComparisonView* m_comparison;
    AnalysisView* m_analysis;
    QPushButton *m_themeBtn, *m_profileBtn;
    QComboBox *m_lang, *m_mode;
};
