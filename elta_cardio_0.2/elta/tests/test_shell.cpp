#include <QtTest>
#include <QTemporaryDir>
#include "gui/common/i18n.h"
#include "adapters/storage/profile_store.h"
#include "adapters/demo/demo_provider.h"
#include "adapters/postgres/real_record_repository.h"
#include "app/main_window.h"
#include "gui/dashboards/home_page.h"

class ShellTest : public QObject
{
    Q_OBJECT
private slots:
    void test_i18n_switch()
    {
        I18n::instance().setLang(I18n::Lang::Ru);
        QCOMPARE(I18n::instance().t("Главная"), QString("Главная"));
        I18n::instance().setLang(I18n::Lang::En);
        QCOMPARE(I18n::instance().t("Главная"), QString("Home"));
        I18n::instance().setLang(I18n::Lang::Ru);
    }

    void test_themes_available()
    {
        QVERIFY(QFile::exists(":/theme_light.qss"));
        QVERIFY(QFile::exists(":/theme_dark.qss"));
    }

    void test_profile_store_roundtrip()
    {
        QTemporaryDir dir;
        JsonProfileStore store(dir.path());
        Profile p; p.name = "RHYTHM"; p.targetFs = 250; p.leads = {"II", "V1"}; p.episodeWindow = 10;
        QVERIFY(store.save({p}));
        const auto loaded = store.load();
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first().name, QString("RHYTHM"));
        QCOMPARE(loaded.first().leads.size(), 2);
    }

    void test_record_deletion()
    {
        DemoRecordRepository repo;
        QVERIFY(repo.records().size() >= 12);
        const QString key = repo.records().first().sourceKey;
        QVERIFY(repo.removeByKey(key));
        for (const auto& r : repo.records()) QVERIFY(r.sourceKey != key);
    }

    void test_all_buttons_have_labels()
    {
        MainWindow window;
        const auto buttons = window.findChildren<QPushButton*>();
        QVERIFY(buttons.size() > 20);
        for (auto* b : buttons) QVERIFY2(!b->text().trimmed().isEmpty(), qPrintable(b->objectName()));
    }

    void test_workspace_mode_separates_demo_and_real_data()
    {
        if (!qEnvironmentVariableIsSet("ELTA_TEST_PGDATABASE")) QSKIP("PostgreSQL not configured");
        MainWindow window;
        DemoRecordRepository demo;
        RealRecordRepository real;
        QString error;
        QVERIFY2(real.probe(&error), qPrintable(error));
        QVERIFY(demo.records().size() >= 12);
        for (const auto& s : real.summaries()) QVERIFY(!s.storageUri.startsWith("demo://"));

        auto* home = static_cast<HomePage*>(window.pageAt(0));
        QVERIFY(home);
        const auto kpis = home->findChildren<QLabel*>();
        QVERIFY(!kpis.isEmpty());
        // В демо-режиме главная показывает реальное число демо-записей, а не фиктивные KPI.
        bool hasDemoCount = false;
        for (auto* label : kpis)
            if (label->text() == QString::number(demo.records().size())) hasDemoCount = true;
        QVERIFY(hasDemoCount);

        window.setWorkspaceMode(WorkspaceMode::Integrated);
        const int realCount = real.summaries().size();
        QVERIFY(realCount > 0);
        bool hasRealCount = false;
        for (auto* label : kpis)
            if (label->text() == QString::number(realCount)) hasRealCount = true;
        QVERIFY(hasRealCount);
        // Никаких фиктивных путей или чисел из прототипа.
        for (auto* label : kpis) QVERIFY(!label->text().contains("8420"));
        auto* table = home->findChild<QTableWidget*>();
        QVERIFY(table);
        for (int r = 0; r < table->rowCount(); ++r)
            QVERIFY2(!table->item(r, 1)->text().startsWith("D:\\Datasets\\"),
                     qPrintable(table->item(r, 1)->text()));

        window.setWorkspaceMode(WorkspaceMode::Demo);
    }
};

QObject* createShellTest() { return new ShellTest; }
#include "test_shell.moc"
