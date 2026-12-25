#include <QtWidgets>
#include <QTimer>
#include "app/main_window.h"

int main(int argc, char** argv)
{
    QApplication app(argc, argv);

    // Developer mode: ELTA Data Studio --screenshot <path> <page-index>
    // Used to produce the reference screenshots in docs/screenshots.
    const QStringList args = app.arguments();
    QSettings cliSettings("ELTA", "DataStudio");
    if (const int li = args.indexOf("--lang"); li >= 0 && li + 1 < args.size())
        cliSettings.setValue("language", args.at(li + 1) == "en" ? 1 : 0);
    if (args.contains("--theme-dark")) cliSettings.setValue("theme", true);
    if (args.contains("--theme-light")) cliSettings.setValue("theme", false);
    if (const int mi = args.indexOf("--mode"); mi >= 0 && mi + 1 < args.size())
        cliSettings.setValue("workspaceMode", args.at(mi + 1) == "integrated" ? 1 : 0);
    const int idx = args.indexOf("--screenshot");
    if (idx >= 0 && idx + 2 < args.size()) {
        const QString path = args.at(idx + 1);
        const int page = args.at(idx + 2).toInt();
        MainWindow window;
        window.resize(1440, 900);
        window.show();
        QTimer::singleShot(600, [&window, path, page, &app] {
            if (page >= 0 && page < window.navCount()) window.selectPage(page);
            QCoreApplication::processEvents();
            window.grab().save(path);
            app.quit();
        });
        return app.exec();
    }

    MainWindow window;
    window.show();
    return app.exec();
}
