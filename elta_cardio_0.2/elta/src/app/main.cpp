#include <QtWidgets>
#include "app/main_window.h"

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    if (QFile f(":/theme.qss"); f.open(QIODevice::ReadOnly)) app.setStyleSheet(f.readAll());
    MainWindow window;
    window.show();
    return app.exec();
}
