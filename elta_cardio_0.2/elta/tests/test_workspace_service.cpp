#include <QtTest>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QDataStream>
#include <cmath>
#include "app/import_service.h"
#include "adapters/wfdb/wfdb_adapter.h"
#include "app/workspace_repository.h"
#include "adapters/demo/demo_provider.h"
#include "adapters/postgres/elta_persistence.h"
#include "adapters/postgres/real_record_repository.h"
#include "storage/hdf5/hdf5_contract.h"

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
        QCOMPARE(spy.count(), 4); // 0-й сигнал "Подготовка" + 3 записи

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

    void test_ptbxl_both_variants_and_unique_record_counts()
    {
#if !defined(ELTA_PTBXL_ROOT)
        QSKIP("PTB-XL 1.0.3 not available");
#else
        if (!qEnvironmentVariableIsSet("ELTA_TEST_PGDATABASE")) QSKIP("PostgreSQL not configured");
        EltaPersistence persistence;
        QString error;
        QVERIFY2(persistence.clean("PTB-XL variants", &error), qPrintable(error));

        ImportService service;
        ImportRequest request;
        request.datasetRoot = QStringLiteral(ELTA_PTBXL_ROOT);
        request.datasetName = "PTB-XL variants";
        request.datasetVersion = "1.0.3";
        request.ecgIds = {1, 12, 200};
        request.variants = {"hr", "lr"};
        request.start = 0;
        request.count = 5000;
        ImportOutcome outcome;
        QVERIFY2(service.importBatch(request, &outcome, &error), qPrintable(error));
        QCOMPARE(outcome.imported, 6);

        RealRecordRepository repo;
        repo.setDatasetFilter("PTB-XL variants");
        const auto list = repo.summaries();
        QCOMPARE(list.size(), 6);
        QSet<QString> keys;
        QSet<QString> records;
        for (const auto& s : list) {
            keys << s.sourceKey;
            records << s.sourceRecordKey;
            QVERIFY(s.representation == "hr" || s.representation == "lr");
            QVERIFY(s.storageAvailable);
            QVERIFY2(verifyHdf5File(s.storageUri, s.channelCount, s.sampleCount, s.nativeFs, &error),
                     qPrintable(error));
        }
        QVERIFY(keys.contains("PTB-XL variants|1|hr"));
        QVERIFY(keys.contains("PTB-XL variants|1|lr"));
        const auto datasets = repo.datasets();
        QCOMPARE(datasets.size(), 1);
        QCOMPARE(datasets.first().recordCount, 3);   // 3 уникальные ЭКГ
        QCOMPARE(datasets.first().signalCount, 6);   // 6 представлений

        // Повторный импорт не создаёт дубликатов.
        QVERIFY2(service.importBatch(request, &outcome, &error), qPrintable(error));
        QCOMPARE(repo.summaries().size(), 6);

        EcgRecord loaded;
        QVERIFY2(repo.loadSignal("PTB-XL variants|1|lr", &loaded, &error), qPrintable(error));
        QCOMPARE(loaded.signal.nativeFs, 100.0);
        QCOMPARE(loaded.channels.size(), 12);
        QCOMPARE(loaded.signal.channels.first().size(), 1000);
#endif
    }

    void test_atomic_hdf5_publication_and_corruption_recovery()
    {
        QTemporaryDir dir;
        EcgIrRecord ir;
        ir.ref.sourceRecordKey = "ATOMIC1";
        ir.ref.adapterVersion = "PTBXLAdapter-1.0.3";
        EcgSignal sig;
        sig.channelCount = 2;
        sig.sampleCount = 100;
        sig.nativeFs = 500.0;
        sig.representation = "hr";
        ir.signalList.push_back(sig);
        for (int c = 0; c < 2; ++c) {
            EcgChannel ch;
            ch.channelIndex = c;
            ch.canonicalLead = c == 0 ? "I" : "II";
            ch.unit = "mV";
            ch.gain = 1000.0;
            ch.adcZero = 0.0;
            ir.channels.push_back(ch);
        }
        SignalBlock block;
        block.channels = 2;
        block.count = 100;
        for (int i = 0; i < 200; ++i) block.values << float(i) * 0.001f;

        QString error;
        const QString path = dir.path() + "/atomic.h5";
        bool published = false;
        QVERIFY2(publishHdf5Atomically(ir, block, path, &published, &error), qPrintable(error));
        QVERIFY(published);
        QVERIFY(verifyHdf5File(path, 2, 100, 500.0, &error));

        // Повторная публикация целого файла не перезаписывает его.
        QVERIFY2(publishHdf5Atomically(ir, block, path, &published, &error), qPrintable(error));
        QVERIFY(!published);

        // Имитация аварийно оборванной записи: обрезаем файл.
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(QByteArray("broken"));
        f.close();
        QVERIFY(!verifyHdf5File(path, 2, 100, 500.0, &error));
        QVERIFY2(publishHdf5Atomically(ir, block, path, &published, &error), qPrintable(error));
        QVERIFY(published);
        QVERIFY(verifyHdf5File(path, 2, 100, 500.0, &error));
        QVERIFY(!QFile::exists(path + ".tmp.h5"));
    }

    void test_import_cancel_and_backend_error_state()
    {
#if !defined(ELTA_PTBXL_ROOT)
        QSKIP("PTB-XL 1.0.3 not available");
#else
        if (!qEnvironmentVariableIsSet("ELTA_TEST_PGDATABASE")) QSKIP("PostgreSQL not configured");
        ImportService service;
        QString error;
        QObject::connect(&service, &ImportService::progress, &service, [&service](int done, int, const QString&) {
            if (done >= 1) service.cancel();
        });
        ImportRequest request;
        request.datasetRoot = QStringLiteral(ELTA_PTBXL_ROOT);
        request.datasetName = "PTB-XL cancel";
        request.datasetVersion = "1.0.3";
        for (int i = 1; i <= 10; ++i) request.ecgIds << i;
        ImportOutcome outcome;
        QVERIFY(!service.importBatch(request, &outcome, &error));
        QVERIFY(outcome.cancelled);
        QVERIFY(outcome.imported < 10);

        // Пустой каталог и ошибка подключения — разные состояния.
        DemoRecordRepository demo;
        RealRecordRepository real;
        QSharedPointer<AppState> state = QSharedPointer<AppState>::create();
        WorkspaceRepository workspace(&demo, &real, state);
        QVERIFY(workspace.checkStatus(&error) != WorkspaceStatus::Error);
        RealRecordRepository broken(QStringLiteral("C:/nonexistent/elta_workspace_catalog.py"));
        WorkspaceRepository brokenWorkspace(&demo, &broken, state);
        state->mode = WorkspaceMode::Integrated;
        QCOMPARE(brokenWorkspace.checkStatus(&error), WorkspaceStatus::Error);
        QVERIFY(!error.isEmpty());
#endif
    }
};

QObject* createWorkspaceServiceTest() { return new WorkspaceServiceTest; }
#include "test_workspace_service.moc"
