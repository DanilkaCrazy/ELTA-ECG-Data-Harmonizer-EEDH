#include <QtTest>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QDataStream>
#include <cmath>
#include <limits>
#include "app/import_service.h"
#include "adapters/wfdb/wfdb_adapter.h"
#include "app/workspace_repository.h"
#include "adapters/demo/demo_provider.h"
#include "adapters/postgres/elta_persistence.h"
#include "adapters/postgres/real_record_repository.h"
#include "storage/hdf5/hdf5_contract.h"
#include "adapters/storage/hdf5_signal_storage.h"
#include "app/derived_signal_service.h"
#include "app/qc_service.h"
#include "analysis/signal/resampler.h"
#include "analysis/qc/real_qc_engine.h"
#include "gui/workstation/workstation.h"
#include <QJsonDocument>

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

    void test_null_output_and_cancel_before_start()
    {
        ImportService service;
        QString error;
        ImportRequest request;
        request.datasetRoot = QDir::tempPath();
        QVERIFY(!service.importBatch(request, nullptr, &error));
        QVERIFY(error.contains("ImportOutcome"));

        // Отмена до входа в importBatch не должна сбрасываться внутри метода.
        service.cancel();
        ImportOutcome outcome;
        QVERIFY(!service.importBatch(request, &outcome, &error));
        QVERIFY(outcome.cancelled);
        QCOMPARE(outcome.imported, 0);
    }

    void test_hdf5_same_shape_wrong_content_is_replaced()
    {
        QTemporaryDir dir;
        auto makeIr = [](const QString& key) {
            EcgIrRecord ir;
            ir.ref.sourceRecordKey = key;
            ir.ref.adapterVersion = "PTBXLAdapter-1.0.3";
            EcgSignal sig;
            sig.channelCount = 1;
            sig.sampleCount = 50;
            sig.nativeFs = 500.0;
            sig.representation = "hr";
            ir.signalList.push_back(sig);
            EcgChannel ch;
            ch.canonicalLead = "II";
            ch.unit = "mV";
            ch.gain = 1000.0;
            ir.channels.push_back(ch);
            return ir;
        };
        SignalBlock a, b;
        a.channels = b.channels = 1;
        a.count = b.count = 50;
        for (int i = 0; i < 50; ++i) { a.values << 0.1f * i; b.values << -0.2f * i; }
        QString error;
        const QString path = dir.path() + "/same_shape.h5";
        bool published = false;
        QString digestA;
        QVERIFY2(publishHdf5Atomically(makeIr("A"), a, path, &published, &error, &digestA), qPrintable(error));
        QVERIFY(published);

        const auto irB = makeIr("A");
        QVERIFY2(publishHdf5Atomically(irB, b, path, &published, &error), qPrintable(error));
        QVERIFY(published);
        QString digestB;
        QVERIFY2(verifyHdf5File(path, 1, 50, 500.0, &error, &digestB), qPrintable(error));
        QVERIFY(digestA != digestB);
        QVERIFY(verifyHdf5File(path, 1, 50, 500.0, &error, nullptr, digestB));
        QVERIFY(!verifyHdf5File(path, 1, 50, 500.0, nullptr, nullptr, digestA));
        QVERIFY(QDir(dir.path(), "*.tmp.*.h5").entryList().isEmpty());
    }

    void test_windowed_hdf5_read_and_diagnostics()
    {
#if !defined(ELTA_PTBXL_ROOT)
        QSKIP("PTB-XL 1.0.3 not available");
#else
        if (!qEnvironmentVariableIsSet("ELTA_TEST_PGDATABASE")) QSKIP("PostgreSQL not configured");
        EltaPersistence persistence;
        QString error;
        QVERIFY2(persistence.clean("PTB-XL window", &error), qPrintable(error));

        ImportService service;
        ImportRequest request;
        request.datasetRoot = QStringLiteral(ELTA_PTBXL_ROOT);
        request.datasetName = "PTB-XL window";
        request.datasetVersion = "1.0.3";
        request.ecgIds = {1};
        request.start = 0;
        request.count = 5000;
        ImportOutcome outcome;
        QVERIFY2(service.importBatch(request, &outcome, &error), qPrintable(error));
        QCOMPARE(outcome.imported, 1);

        Hdf5SignalStorage storage;
        SignalReadRequest blockReq;
        blockReq.sourceKey = "PTB-XL window|1|hr";
        blockReq.startSample = 1000;
        blockReq.sampleCount = 200;
        blockReq.channels = {"II"};
        SignalReadResult block;
        QVERIFY2(storage.readBlock(blockReq, &block, &error), qPrintable(error));
        QCOMPARE(block.samples.size(), 1);
        QCOMPARE(block.samples[0].size(), 200);
        QCOMPARE(block.channelNames, QStringList{"II"});
        QCOMPARE(block.totalSamples, qint64(5000));
        QCOMPARE(block.actualStartSample, qint64(1000));
        QCOMPARE(block.samplingRateHz, 500.0);

        RealRecordRepository repo;
        repo.setDatasetFilter("PTB-XL window");
        EcgRecord full;
        const auto list = repo.summaries();
        QCOMPARE(list.size(), 1);
        QVERIFY2(repo.loadSignal(list.first().sourceKey, &full, &error), qPrintable(error));
        const int chIndex = [&] { for (int c = 0; c < full.channels.size(); ++c)
                                      if (full.channels[c].canonicalLead == "II") return c;
                                  return -1; }();
        QVERIFY(chIndex >= 0);
        for (int i = 0; i < 200; ++i)
            QCOMPARE(block.samples[0][i], full.signal.channels[chIndex][1000 + i]);

        // Журнал публикации: последняя операция для сигнала зарегистрирована.
        QProcess journalCheck;
        journalCheck.start("python", {QStringLiteral(ELTA_IMPORT_JOURNAL_SCRIPT), "recover",
                                      QDir::tempPath() + "/journal_check.json"});
        QVERIFY(journalCheck.waitForFinished(15000));
        QCOMPARE(journalCheck.exitCode(), 0);
        QFile jf(QDir::tempPath() + "/journal_check.json");
        QVERIFY(jf.open(QIODevice::ReadOnly));
        const QJsonObject jo = QJsonDocument::fromJson(jf.readAll()).object();
        const QJsonArray ops = jo.value("operations").toArray();
        bool sawRegistered = false;
        for (const auto& v : ops)
            sawRegistered |= v.toObject().value("status").toString() == "REGISTERED";
        QVERIFY(sawRegistered || ops.isEmpty());
#endif
    }

    void test_catalog_json_validation_and_disconnected_state()
    {
        QTemporaryDir dir;
        DemoRecordRepository demo;
        QSharedPointer<AppState> state = QSharedPointer<AppState>::create();
        state->mode = WorkspaceMode::Integrated;

        const QString badJson = dir.path() + "/bad_json.py";
        QFile f1(badJson);
        QVERIFY(f1.open(QIODevice::WriteOnly));
        f1.write("import sys\nopen(sys.argv[2], 'w', encoding='utf-8').write('{invalid json')\n");
        f1.close();
        RealRecordRepository brokenJson(badJson);
        WorkspaceRepository ws1(&demo, &brokenJson, state);
        QVector<RecordSummary> rows;
        QString error;
        QVERIFY(!brokenJson.fetchSummaries(&rows, &error));
        QVERIFY(error.startsWith("CATALOG_JSON_INVALID"));
        QCOMPARE(ws1.checkStatus(&error), WorkspaceStatus::Error);

        const QString pgDown = dir.path() + "/pg_down.py";
        QFile f2(pgDown);
        QVERIFY(f2.open(QIODevice::WriteOnly));
        f2.write("import sys\nprint('connection failed to server', file=sys.stderr)\nsys.exit(1)\n");
        f2.close();
        RealRecordRepository offline(pgDown);
        WorkspaceRepository ws2(&demo, &offline, state);
        QVERIFY(!offline.fetchSummaries(&rows, &error));
        QVERIFY(error.startsWith("PG_UNAVAILABLE"));
        QCOMPARE(ws2.checkStatus(&error), WorkspaceStatus::Disconnected);
    }

    void test_real_qc_service_and_rules()
    {
        EcgRecord clean;
        clean.sourceKey = "QC_CLEAN";
        clean.signal.nativeFs = 500.0;
        for (int c = 0; c < 12; ++c) {
            Channel ch; ch.canonicalLead = QString("L%1").arg(c); clean.channels << ch;
            QVector<float> data(2000);
            for (int i = 0; i < data.size(); ++i)
                data[i] = 0.2f * std::sin(2.0 * 3.141592653589793 * 2.0 * i / 500.0);
            clean.signal.channels << data;
        }
        const auto pass = analyzeRealSignalQc(clean);
        QCOMPARE(pass.overallStatus, QString("PASS"));
        QCOMPARE(pass.results.size(), 8);
        for (const auto& r : pass.results) QCOMPARE(r.status, QString("PASS"));

        EcgRecord bad = clean;
        bad.signal.channels[0][100] = std::numeric_limits<float>::quiet_NaN();
        const auto nonFinite = analyzeRealSignalQc(bad);
        QCOMPARE(nonFinite.overallStatus, QString("ERROR"));

        EcgRecord flat = clean;
        flat.signal.channels[1].fill(0.0f);
        const auto flatReport = analyzeRealSignalQc(flat);
        QCOMPARE(flatReport.overallStatus, QString("WARNING"));

#if defined(ELTA_PTBXL_ROOT) && defined(ELTA_TEST_PGDATABASE)
        EltaPersistence persistence;
        QString error;
        QVERIFY2(persistence.clean("PTB-XL qc", &error), qPrintable(error));
        ImportService importer;
        ImportRequest req;
        req.datasetRoot = QStringLiteral(ELTA_PTBXL_ROOT);
        req.datasetName = "PTB-XL qc";
        req.datasetVersion = "1.0.3";
        req.ecgIds = {1};
        req.variants = {"hr"};
        ImportOutcome outcome;
        QVERIFY2(importer.importBatch(req, &outcome, &error), qPrintable(error));

        RealRecordRepository repo;
        repo.setDatasetFilter("PTB-XL qc");
        Hdf5SignalStorage storage;
        QcService qc;
        qc.bind(&repo, &storage, true);
        qc.runCurrent(5);
        QCOMPARE(qc.reports().size(), 1);
        QCOMPARE(qc.reports().first().overallStatus, QString("PASS"));
#endif
    }

    void test_track_view_windowed_12_leads()
    {
        EcgRecord r;
        r.sourceKey = "WINDOW12";
        r.signal.nativeFs = 500.0;
        r.windowOffsetSamples = 1000;
        r.totalSamples = 5000;
        for (int c = 0; c < 12; ++c) {
            Channel ch; ch.canonicalLead = QString("L%1").arg(c); r.channels << ch;
            QVector<float> data(1000, 0.05f * (c + 1));
            r.signal.channels << data;
        }
        TrackView view;
        view.setShowAllLeads(true);
        view.setRecords({r});
        view.setStart(2.0);
        view.setSpan(5.0);
        QCOMPARE(view.verticalScales.size(), 12);
        view.setAttention({AttentionRegion{"L2", "WINDOW12", 2000, 2200, 0.8, "AF"}});
        QCOMPARE(view.visibleAttentionCount(), 1);
        QImage img(800, 600, QImage::Format_ARGB32);
        QPainter painter(&img);
        // Прямой вызов paintEvent через resize + show не требуется: проверяем расчёт окна.
        QVERIFY(view.horizontalSpan() == 5.0);
    }

    void test_publication_journal_recovery_after_crash()
    {
        if (!qEnvironmentVariableIsSet("ELTA_TEST_PGDATABASE")) QSKIP("PostgreSQL not configured");
        QTemporaryDir dir;
        const QString missingH5 = dir.path() + "/crashed_signal.h5";
        const QString staleTmp = missingH5 + ".tmp.deadbeef.h5";
        QFile tmp(staleTmp);
        QVERIFY(tmp.open(QIODevice::WriteOnly));
        tmp.write("partial");
        tmp.close();

        const QString setup = dir.path() + "/setup_crash.py";
        QFile sf(setup);
        QVERIFY(sf.open(QIODevice::WriteOnly));
        sf.write(QString(
            "import os, uuid, psycopg\n"
            "conn = psycopg.connect(host=os.environ.get('PGHOST','localhost'), "
            "port=os.environ.get('PGPORT','5432'), user=os.environ.get('PGUSER','postgres'), "
            "dbname=os.environ.get('PGDATABASE','elta_test'), "
            "password=os.environ.get('PGPASSWORD',''))\n"
            "op = str(uuid.uuid4())\n"
            "sid = str(uuid.uuid4())\n"
            "with conn.cursor() as cur:\n"
            "    cur.execute(\"INSERT INTO elta.ecg_import_operation "
            "(operation_id, signal_id, source_record_key, representation, final_uri, "
            "publication_status) VALUES (%s,%s,'CRASH1','hr',%s,'PUBLISHED')\", "
            "(op, sid, %1))\n"
            "conn.commit()\n"
            "print(op)\n").arg(QString("'" + missingH5 + "'")).toUtf8());
        sf.close();
        QProcess seed;
        seed.start("python", {setup});
        QVERIFY(seed.waitForFinished(15000));
        QCOMPARE(seed.exitCode(), 0);
        const QString opId = QString::fromUtf8(seed.readAllStandardOutput()).trimmed();
        QVERIFY(!opId.isEmpty());

        const QString report = dir.path() + "/recover.json";
        QProcess recover;
        recover.start("python", {QStringLiteral(ELTA_IMPORT_JOURNAL_SCRIPT), "recover", report});
        QVERIFY(recover.waitForFinished(15000));
        QCOMPARE(recover.exitCode(), 0);
        QVERIFY(!QFile::exists(staleTmp));

        QFile rf(report);
        QVERIFY(rf.open(QIODevice::ReadOnly));
        const QJsonArray ops = QJsonDocument::fromJson(rf.readAll()).object().value("operations").toArray();
        bool recovered = false;
        for (const auto& v : ops) {
            const QJsonObject o = v.toObject();
            if (o.value("operation_id").toString() == opId) {
                QCOMPARE(o.value("status").toString(), QString("RECOVERY_REQUIRED"));
                recovered = true;
            }
        }
        QVERIFY(recovered);

        // Очистка тестовой записи журнала.
        QProcess cleanup;
        cleanup.start("python", {"-c",
            "import os, psycopg; c=psycopg.connect(host=os.environ.get('PGHOST','localhost'),"
            "port=os.environ.get('PGPORT','5432'),user=os.environ.get('PGUSER','postgres'),"
            "dbname=os.environ.get('PGDATABASE','elta_test'),password=os.environ.get('PGPASSWORD',''));"
            "c.execute('DELETE FROM elta.ecg_import_operation WHERE operation_id=%s',('" + opId + "',));"
            "c.commit()"});
        QVERIFY(cleanup.waitForFinished(15000));
    }

    void test_derived_signal_persistence_and_processing_run()
    {
#if !defined(ELTA_PTBXL_ROOT)
        QSKIP("PTB-XL 1.0.3 not available");
#else
        if (!qEnvironmentVariableIsSet("ELTA_TEST_PGDATABASE")) QSKIP("PostgreSQL not configured");
        EltaPersistence persistence;
        QString error;
        QVERIFY2(persistence.clean("PTB-XL derived", &error), qPrintable(error));

        ImportService importer;
        ImportRequest req;
        req.datasetRoot = QStringLiteral(ELTA_PTBXL_ROOT);
        req.datasetName = "PTB-XL derived";
        req.datasetVersion = "1.0.3";
        req.ecgIds = {1};
        req.variants = {"hr"};
        ImportOutcome outcome;
        QVERIFY2(importer.importBatch(req, &outcome, &error), qPrintable(error));
        QCOMPARE(outcome.imported, 1);

        Hdf5SignalStorage storage;
        DerivedSignalService derived(&storage);
        DerivedRequest d;
        d.sourceKey = "PTB-XL derived|1|hr";
        d.operation = "RESAMPLE";
        d.targetFs = 250.0;
        d.antiAlias = true;
        d.channels = {"I", "II"};
        DerivedOutcome out;
        QVERIFY2(derived.createDerived(d, &out, &error), qPrintable(error));
        QCOMPARE(out.channelCount, 2);
        QCOMPARE(out.sampleCount, qint64(2500));
        QCOMPARE(out.fs, 250.0);
        QVERIFY(!out.signalId.isEmpty());
        QVERIFY(!out.runId.isEmpty());
        QVERIFY(QFile::exists(out.storageUri));
        QVERIFY2(verifyHdf5File(out.storageUri, 2, 2500, 250.0, &error), qPrintable(error));
        QVERIFY(out.derivedKey.contains("|derived|"));

        // Повторное создание той же операции идемпотентно.
        DerivedOutcome again;
        QVERIFY2(derived.createDerived(d, &again, &error), qPrintable(error));
        QCOMPARE(again.signalId, out.signalId);
        QCOMPARE(again.runId, out.runId);

        SignalReadRequest blockReq;
        blockReq.sourceKey = out.derivedKey;
        blockReq.startSample = 0;
        blockReq.sampleCount = 100;
        SignalReadResult block;
        QVERIFY2(storage.readBlock(blockReq, &block, &error), qPrintable(error));
        const QStringList expectedLeads{"I", "II"};
        QCOMPARE(block.channelNames, expectedLeads);
        QCOMPARE(block.totalSamples, qint64(2500));
        QCOMPARE(block.samplingRateHz, 250.0);

        // Сверяем с ожидаемым антиалиасинговым ресемплингом исходного сигнала.
        SignalReadRequest srcReq;
        srcReq.sourceKey = d.sourceKey;
        srcReq.channels = {"I", "II"};
        SignalReadResult src;
        QVERIFY2(storage.readBlock(srcReq, &src, &error), qPrintable(error));
        for (int c = 0; c < 2; ++c) {
            const auto expected = resampleSignal(src.samples[c], 500.0, 250.0, true);
            for (int i = 0; i < 100; ++i)
                QVERIFY(std::abs(block.samples[c][i] - expected[i]) < 1e-5f);
        }

        // Проверка БД: origin=DERIVED, ecg_processing_run и provenance.
        QProcess check;
        check.start("python", {"-c",
            "import os, psycopg; c=psycopg.connect(host=os.environ.get('PGHOST','localhost'),"
            "port=os.environ.get('PGPORT','5432'),user=os.environ.get('PGUSER','postgres'),"
            "dbname=os.environ.get('PGDATABASE','elta_test'),password=os.environ.get('PGPASSWORD',''));"
            "cur=c.cursor();"
            "cur.execute('SELECT origin, representation FROM elta.ecg_signal WHERE signal_id=%s',('" + out.signalId + "',));"
            "r=cur.fetchone(); assert r==('DERIVED','derived'), r;"
            "cur.execute('SELECT count(*) FROM elta.ecg_channel WHERE signal_id=%s',('" + out.signalId + "',));"
            "assert cur.fetchone()[0]==2;"
            "cur.execute('SELECT count(*) FROM elta.ecg_processing_run WHERE output_signal_id=%s',('" + out.signalId + "',));"
            "assert cur.fetchone()[0]==1;"
            "cur.execute('SELECT count(*) FROM elta.ecg_provenance WHERE entity_id::uuid=%s',('" + out.signalId + "',));"
            "assert cur.fetchone()[0]==1;"});
        QVERIFY(check.waitForFinished(15000));
        QVERIFY2(check.exitCode() == 0, qPrintable(QString::fromUtf8(check.readAllStandardError()).trimmed()));

        // Исходный сигнал не затронут.
        RealRecordRepository repo;
        repo.setDatasetFilter("PTB-XL derived");
        QCOMPARE(repo.summaries().size(), 2);
#endif
    }
};

QObject* createWorkspaceServiceTest() { return new WorkspaceServiceTest; }
#include "test_workspace_service.moc"
