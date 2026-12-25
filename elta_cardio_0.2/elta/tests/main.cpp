#include <QtTest>
#include <QApplication>
#include <QDir>
#include "test_registry.h"

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    const QVector<QObject* (*)()> factories = {createDomainTest, createScanTest, createStorageTest, createLabelsTest, createQcTest, createSignalTest, createChartsTest, createWorkstationTest, createDashboardsTest, createModelsTest, createMetricsTest, createExperimentsUiTest, createIntegrationTest, createResamplerTest, createShellTest, createSchemaContractTest, createEcgIrTest, createAdapterContractTest, createHdf5ContractTest, createOmopExportTest, createHarmonizerContractTest, createMitbihSliceTest, createPostgresSliceTest, createChapmanSliceTest, createPtbxlSliceTest, createWorkspaceServiceTest};
    int result = 0;
    for (qsizetype i = 0; i < factories.size(); ++i) {
        QObject* suite = factories[i]();
        const QString out = QDir::tempPath() + "/elta_suite_" + QString::number(i) + ".xml";
        QByteArray a0 = QByteArray::number(argc > 0 ? 1 : 0);
        QByteArray a1 = "-o";
        QByteArray a2 = (out + ",xml").toUtf8();
        char* args[3] = {a0.data(), a1.data(), a2.data()};
        result += QTest::qExec(suite, 3, args);
        delete suite;
    }
    return result;
}
