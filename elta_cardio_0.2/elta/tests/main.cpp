#include <QtTest>
#include <QApplication>
#include "test_registry.h"

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QObject* suite = createDomainTest();
    const int result = QTest::qExec(suite, argc, argv);
    delete suite;
    return result;
}
