#include <QtTest>
#include <QSignalSpy>
#include <cmath>
#include "app/import_service.h"
#include "adapters/postgres/elta_persistence.h"
#include "adapters/postgres/real_record_repository.h"

class WorkspaceServiceTest : public QObject
{
    Q_OBJECT
private slots:
    void test_ptbxl_import_catalog_and_load()
    {
#if !defined(ELTA_PTBXL_ROOT)
        QSKIP("PTB-XL 1.0.3 not available");
#else
        if (!qEnvironmentVariableIsSet("ELTA_TEST_PGDATABASE")) QSKIP("PostgreSQL not configured");
        EltaPersistence persistence;
        QString error;
        QVERIFY2(persistence.clean("PTB-XL service", &error), qPrintable(error));

        ImportService service;
        QSignalSpy spy(&service, &ImportService::progress);
        ImportRequest request;
        request.datasetRoot = QStringLiteral(ELTA_PTBXL_ROOT);
        request.datasetName = "PTB-XL service";
        request.datasetVersion = "1.0.3";
        request.ecgIds = {1, 12, 200};
        request.start = 0;
        request.count = 5000;
        ImportOutcome outcome;
        QVERIFY2(service.importBatch(request, &outcome, &error), qPrintable(error));
        QCOMPARE(outcome.imported, 3);
        QCOMPARE(outcome.failed, 0);
        QCOMPARE(spy.count(), 3);

        RealRecordRepository repo;
        repo.setDatasetFilter("PTB-XL service");
        QVERIFY2(repo.probe(&error), qPrintable(error));
        const auto list = repo.summaries();
        QCOMPARE(list.size(), 3);
        const auto datasets = repo.datasets();
        QCOMPARE(datasets.size(), 1);
        QCOMPARE(datasets.first().signalCount, 3);

        RecordSummary first;
        for (const auto& s : list) {
            QCOMPARE(s.sourceKey.split('|').first(), QString("PTB-XL service"));
            QCOMPARE(s.channelCount, 12);
            QCOMPARE(s.nativeFs, 500.0);
            QCOMPARE(s.sampleCount, qint64(5000));
            QCOMPARE(s.splitPartition, QString("TRAIN"));
            QVERIFY(s.recordLevelAnnotations >= 1);
            QVERIFY(QFile::exists(s.storageUri));
            if (s.sourceRecordKey == "12") first = s;
        }
        QCOMPARE(first.subjectKey, QString("11031"));
        QCOMPARE(first.splitFold, 8);
        QCOMPARE(first.representation, QString("hr"));

        EcgRecord loaded;
        QVERIFY2(repo.loadSignal(first.sourceKey, &loaded, &error), qPrintable(error));
        QCOMPARE(loaded.channels.size(), 12);
        QCOMPARE(loaded.channels.first().canonicalLead, QString("I"));
        QCOMPARE(loaded.channels.last().canonicalLead, QString("V6"));
        QCOMPARE(loaded.signal.channels.size(), 12);
        QCOMPARE(loaded.signal.channels.first().size(), 5000);
        QCOMPARE(loaded.signal.nativeFs, 500.0);
        QVERIFY(std::isfinite(loaded.signal.channels[0][0]));

        QVERIFY2(repo.removeByKey(first.sourceKey), qPrintable(error));
        QCOMPARE(repo.summaries().size(), 2);
#endif
    }

    void test_wfdb_import_and_load()
    {
#if !defined(ELTA_MITBIH_RECORD)
        QSKIP("MIT-BIH record not available");
#else
        if (!qEnvironmentVariableIsSet("ELTA_TEST_PGDATABASE")) QSKIP("PostgreSQL not configured");
        EltaPersistence persistence;
        QString error;
        QVERIFY2(persistence.clean("MIT-BIH service", &error), qPrintable(error));

        ImportService service;
        ImportRequest request;
        request.datasetRoot = QFileInfo(QStringLiteral(ELTA_MITBIH_RECORD)).absolutePath();
        request.datasetName = "MIT-BIH service";
        request.datasetVersion = "1.0.0";
        request.wfdbRecords = {QStringLiteral(ELTA_MITBIH_RECORD)};
        request.start = 0;
        request.count = 3600;
        ImportOutcome outcome;
        QVERIFY2(service.importBatch(request, &outcome, &error), qPrintable(error));
        QCOMPARE(outcome.imported, 1);

        RealRecordRepository repo;
        repo.setDatasetFilter("MIT-BIH service");
        const auto list = repo.summaries();
        QCOMPARE(list.size(), 1);
        QCOMPARE(list.first().channelCount, 2);
        QCOMPARE(list.first().sampleCount, qint64(3600));
        EcgRecord loaded;
        QVERIFY2(repo.loadSignal(list.first().sourceKey, &loaded, &error), qPrintable(error));
        QCOMPARE(loaded.channels.size(), 2);
        QCOMPARE(loaded.channels[0].canonicalLead, QString("MLII"));
        QCOMPARE(loaded.signal.channels[0].size(), 3600);
#endif
    }
};

QObject* createWorkspaceServiceTest() { return new WorkspaceServiceTest; }
#include "test_workspace_service.moc"
