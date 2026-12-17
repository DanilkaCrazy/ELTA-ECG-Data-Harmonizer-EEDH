#include <QtTest>
#include <QTemporaryDir>
#include "gui/common/i18n.h"
#include "adapters/storage/profile_store.h"
#include "adapters/demo/demo_provider.h"
#include "app/main_window.h"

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
};

QObject* createShellTest() { return new ShellTest; }
#include "test_shell.moc"
