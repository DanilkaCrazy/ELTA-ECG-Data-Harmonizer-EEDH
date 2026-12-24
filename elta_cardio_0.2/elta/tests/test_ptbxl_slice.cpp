#include <QtTest>
#include <QTemporaryDir>
#include <QProcess>
#include <QDataStream>
#include <cmath>
#include <QMap>
#include <QSet>
#include "adapters/ptbxl/ptbxl_adapter.h"
#include "adapters/wfdb/wfdb_adapter.h"
#include "adapters/postgres/elta_persistence.h"
#include "storage/hdf5/hdf5_contract.h"

namespace {
QString signalPathFor(const QString& root, int ecgId, const QString& variant)
{
    const QString folder = QString::number((ecgId / 1000) * 1000).rightJustified(5, '0');
    const QString name = QString::number(ecgId).rightJustified(5, '0') + "_" + variant;
    return root + "/records" + (variant == "lr" ? "100" : "500") + "/" + folder + "/" + name;
}

bool writeHdf5(const EcgIrRecord& ir, const QString& root, const QTemporaryDir& dir,
               const QString& variant, QString* outPath, QString* error)
{
    const auto& sig = ir.signalList[0];
    WfdbAdapter wfdb;
    SignalBlock block;
    if (!wfdb.readSignalBlock(signalPathFor(root, ir.ref.sourceRecordKey.toInt(), variant),
                              0, sig.sampleCount, &block, error)) return false;
    const QString raw = dir.path() + "/" + ir.ref.sourceRecordKey + "_" + variant + ".bin";
    QFile rawFile(raw);
    if (!rawFile.open(QIODevice::WriteOnly)) { *error = "raw write failed"; return false; }
    QDataStream ds(&rawFile);
    ds.setByteOrder(QDataStream::LittleEndian);
    ds.setFloatingPointPrecision(QDataStream::SinglePrecision);
    for (float v : block.values) ds << v;
    rawFile.close();

    Hdf5Descriptor h5;
    h5.recordKey = ir.ref.sourceRecordKey;
    h5.dataPath = raw;
    h5.channelCount = sig.channelCount;
    h5.sampleCount = sig.sampleCount;
    h5.nativeFs = sig.nativeFs;
    h5.adapterVersion = ir.ref.adapterVersion;
    for (const auto& ch : ir.channels) {
        h5.leadNames << ch.canonicalLead;
        h5.units << ch.unit;
        h5.gains << ch.gain.value_or(0.0);
        h5.adcZero << ch.adcZero.value_or(0.0);
        h5.availability << ch.available;
    }
    const QString descriptor = dir.path() + "/" + ir.ref.sourceRecordKey + "_" + variant + ".json";
    QFile dj(descriptor);
    if (!dj.open(QIODevice::WriteOnly)) { *error = "descriptor write failed"; return false; }
    dj.write(QJsonDocument(h5.toJson()).toJson());
    dj.close();
    *outPath = dir.path() + "/" + ir.ref.sourceRecordKey + "_" + variant + ".h5";
    QProcess writer;
    writer.start("python", {QString(ELTA_TEST_SOURCE_DIR) + "/python/hdf5_writer.py", descriptor, *outPath});
    if (!writer.waitForFinished(30000) || writer.exitCode() != 0) {
        *error = QString::fromUtf8(writer.readAllStandardError()).trimmed();
        return false;
    }
    return true;
}
}

class PtbxlSliceTest : public QObject
{
    Q_OBJECT
private slots:
    void test_metadata_and_database_integrity()
    {
#if !defined(ELTA_PTBXL_ROOT)
        QSKIP("PTB-XL 1.0.3 not available");
#else
        PtbxlAdapter adapter;
        QString error;
        PtbxlMetadata meta;
        QVERIFY2(adapter.readMetadata(QStringLiteral(ELTA_PTBXL_ROOT), 1, &meta, &error), qPrintable(error));
        QCOMPARE(meta.ecgId, 1);
        QCOMPARE(meta.patientId, 15709);
        QCOMPARE(meta.fold, 3);
        QCOMPARE(meta.codes.size(), 3);
        QCOMPARE(meta.codes[0].code, QString("NORM"));
        QCOMPARE(meta.codes[0].value, 100.0);
        QCOMPARE(meta.codes[1].value, 0.0);

        QJsonObject report;
        QVERIFY2(adapter.validateDatabase(QStringLiteral(ELTA_PTBXL_ROOT), &report, &error), qPrintable(error));
        QCOMPARE(report.value("total").toInt(), 21799);
        QCOMPARE(report.value("unique_ecg_ids").toInt(), 21799);
        QCOMPARE(report.value("duplicates").toInt(), 0);
#endif
    }

    void test_signal_hr_and_lr_are_distinct_representations()
    {
#if !defined(ELTA_PTBXL_ROOT)
        QSKIP("PTB-XL 1.0.3 not available");
#else
        PtbxlAdapter adapter;
        QString error;
        const auto hr = adapter.buildRecord(QStringLiteral(ELTA_PTBXL_ROOT), 1, "hr", 0, 5000, &error);
        QVERIFY2(!hr.signalList.empty(), qPrintable(error));
        QCOMPARE(*hr.signalList[0].nativeFs, 500.0);
        QCOMPARE(hr.signalList[0].sampleCount, 5000);
        QCOMPARE(hr.channels.size(), std::size_t(12));
        QCOMPARE(hr.channels[0].canonicalLead, QString("I"));
        QCOMPARE(hr.channels[11].canonicalLead, QString("V6"));
        QVERIFY(!hr.annotations.empty());
        QCOMPARE(toDbString(hr.annotations[0].level), QString("RECORD"));
        QVERIFY(!hr.annotations[0].sampleIndex.has_value());
        QVERIFY(!hr.annotations[0].startSample.has_value());
        QCOMPARE(hr.annotations[0].status, MappingStatus::Unmapped); // NORM=100
        QCOMPARE(hr.annotations[1].status, MappingStatus::UnknownStatus);  // value=0
        QVERIFY(hr.split.has_value());
        QCOMPARE(hr.membership->fold, 3);
        QCOMPARE(hr.membership->partition, QString("TRAIN"));
        QCOMPARE(hr.membership->subjectKey, QString("15709"));

        const auto lr = adapter.buildRecord(QStringLiteral(ELTA_PTBXL_ROOT), 1, "lr", 0, 1000, &error);
        QVERIFY2(!lr.signalList.empty(), qPrintable(error));
        QCOMPARE(*lr.signalList[0].nativeFs, 100.0);
        QVERIFY(hr.signalList[0].importFingerprint != lr.signalList[0].importFingerprint);
        QVERIFY(hr.sourceManifest.value("files").toObject().contains("ptbxl_database.csv"));
#endif
    }

    void test_patient_multiple_records_and_persistence()
    {
#if !defined(ELTA_PTBXL_ROOT)
        QSKIP("PTB-XL 1.0.3 not available");
#else
        if (!qEnvironmentVariableIsSet("ELTA_TEST_PGDATABASE")) QSKIP("PostgreSQL not configured");
        PtbxlAdapter adapter;
        EltaPersistence persistence;
        QString error;
        QVERIFY2(persistence.clean("PTB-XL", &error), qPrintable(error));
        PersistenceOptions options;
        options.datasetName = "PTB-XL";
        options.datasetVersion = "1.0.3";

        QTemporaryDir dir;
        for (int ecgId : {12, 200}) {
            const auto ir = adapter.buildRecord(QStringLiteral(ELTA_PTBXL_ROOT), ecgId, "hr", 0, 5000, &error);
            QVERIFY2(!ir.signalList.empty(), qPrintable(error));
            QCOMPARE(ir.membership->fold, 8);
            QCOMPARE(ir.membership->subjectKey, QString("11031"));
            const QString h5 = dir.path() + "/" + QString::number(ecgId) + ".h5";
            QVERIFY2(persistence.importRecord(ir, options, h5, &error), qPrintable(error));
            PersistenceCounts counts;
            QVERIFY2(persistence.verify("PTB-XL", QString::number(ecgId),
                                        ir.signalList[0].importFingerprint, &counts, &error), qPrintable(error));
            QCOMPARE(counts.signalCount, 1);
            QCOMPARE(counts.channels, 12);
            QCOMPARE(counts.splitRows, 1);
            QVERIFY(counts.recordLevelAnnotations >= 1);
            QCOMPARE(counts.subjectKey, QString("11031"));
            QCOMPARE(counts.splitName, QString("PTB-XL-official"));
            QCOMPARE(counts.splitSubjectKey, QString("11031"));
            QCOMPARE(counts.splitFold, 8);
            QCOMPARE(counts.splitPartition, QString("TRAIN"));
        }
#endif
    }

    void test_hdf5_roundtrip_of_real_hr_signal()
    {
#if !defined(ELTA_PTBXL_ROOT)
        QSKIP("PTB-XL 1.0.3 not available");
#else
        PtbxlAdapter adapter;
        QString error;
        const auto ir = adapter.buildRecord(QStringLiteral(ELTA_PTBXL_ROOT), 1, "hr", 0, 5000, &error);
        QVERIFY2(!ir.signalList.empty(), qPrintable(error));
        const auto& sig = ir.signalList[0];
        QCOMPARE(sig.sampleCount, 5000);

        WfdbAdapter wfdb;
        SignalBlock block;
        QVERIFY2(wfdb.readSignalBlock(QStringLiteral(ELTA_PTBXL_ROOT) +
                                      QStringLiteral("/records500/00000/00001_hr"), 0, 5000, &block, &error),
                 qPrintable(error));
        QTemporaryDir dir;
        const QString raw = dir.path() + "/samples.bin";
        QFile rawFile(raw);
        QVERIFY(rawFile.open(QIODevice::WriteOnly));
        QDataStream ds(&rawFile);
        ds.setByteOrder(QDataStream::LittleEndian);
        ds.setFloatingPointPrecision(QDataStream::SinglePrecision);
        for (float v : block.values) ds << v;
        rawFile.close();

        Hdf5Descriptor h5;
        h5.recordKey = ir.ref.sourceRecordKey;
        h5.dataPath = raw;
        h5.channelCount = sig.channelCount;
        h5.sampleCount = sig.sampleCount;
        h5.nativeFs = sig.nativeFs;
        h5.adapterVersion = ir.ref.adapterVersion;
        for (const auto& ch : ir.channels) {
            h5.leadNames << ch.canonicalLead;
            h5.units << ch.unit;
            h5.gains << ch.gain.value_or(0.0);
            h5.adcZero << ch.adcZero.value_or(0.0);
            h5.availability << ch.available;
        }
        const QString descriptor = dir.path() + "/h5.json";
        QFile dj(descriptor);
        QVERIFY(dj.open(QIODevice::WriteOnly));
        dj.write(QJsonDocument(h5.toJson()).toJson());
        dj.close();
        const QString h5Path = dir.path() + "/00001_hr.h5";
        QProcess writer;
        writer.start("python", {QString(ELTA_TEST_SOURCE_DIR) + "/python/hdf5_writer.py", descriptor, h5Path});
        QVERIFY(writer.waitForFinished(30000));
        QCOMPARE(writer.exitCode(), 0);

        const QString back = dir.path() + "/back.bin";
        const QString metaPath = dir.path() + "/meta.json";
        QProcess reader;
        reader.start("python", {QString(ELTA_TEST_SOURCE_DIR) + "/python/hdf5_reader.py", h5Path, back, metaPath});
        QVERIFY(reader.waitForFinished(30000));
        QCOMPARE(reader.exitCode(), 0);

        QFile mf(metaPath);
        QVERIFY(mf.open(QIODevice::ReadOnly));
        const QJsonObject meta = QJsonDocument::fromJson(mf.readAll()).object();
        QCOMPARE(meta.value("shape").toArray().size(), 2);
        QCOMPARE(meta.value("shape").toArray()[0].toInt(), 12);
        QCOMPARE(meta.value("shape").toArray()[1].toInt(), 5000);
        QCOMPARE(meta.value("axis_order").toString(), QString("channel,sample"));
        QCOMPARE(meta.value("sample_representation").toString(), QString("PHYSICAL_FLOAT32"));
        QCOMPARE(meta.value("sampling_rate_hz").toDouble(), 500.0);
        QCOMPARE(meta.value("lead_names").toArray().size(), 12);
        QCOMPARE(meta.value("lead_names").toArray()[0].toString(), QString("I"));
        QCOMPARE(meta.value("lead_names").toArray()[11].toString(), QString("V6"));
        QCOMPARE(meta.value("units").toArray()[0].toString(), QString("mV"));
        QCOMPARE(meta.value("gain").toArray()[0].toDouble(), 1000.0);

        QFile backFile(back);
        QVERIFY(backFile.open(QIODevice::ReadOnly));
        QDataStream in(&backFile);
        in.setByteOrder(QDataStream::LittleEndian);
        in.setFloatingPointPrecision(QDataStream::SinglePrecision);
        QVERIFY(block.values.size() == 12 * 5000);
        for (int i = 0; i < 500; ++i) {
            float actual = 0.0f;
            in >> actual;
            QVERIFY(std::abs(actual - block.values[i]) < 1e-6f);
        }
#endif
    }

    void test_fresh_reimport_is_idempotent_and_split_consistent()
    {
#if !defined(ELTA_PTBXL_ROOT)
        QSKIP("PTB-XL 1.0.3 not available");
#else
        if (!qEnvironmentVariableIsSet("ELTA_TEST_PGDATABASE")) QSKIP("PostgreSQL not configured");
        PtbxlAdapter adapter;
        EltaPersistence persistence;
        QString error;
        QVERIFY2(persistence.clean("PTB-XL", &error), qPrintable(error));
        PersistenceOptions options;
        options.datasetName = "PTB-XL";
        options.datasetVersion = "1.0.3";

        const auto first = adapter.buildRecord(QStringLiteral(ELTA_PTBXL_ROOT), 12, "hr", 0, 5000, &error);
        QVERIFY2(!first.signalList.empty(), qPrintable(error));
        QVERIFY2(persistence.importRecord(first, options, "signals/ptbxl/12.h5", &error), qPrintable(error));
        // Свежий вызов адаптера создаёт новые QUUID в ECG-IR; БД не должна
        // дублировать signal, provenance или membership.
        const auto again = adapter.buildRecord(QStringLiteral(ELTA_PTBXL_ROOT), 12, "hr", 0, 5000, &error);
        QVERIFY2(!again.signalList.empty(), qPrintable(error));
        QVERIFY(first.signalList[0].signalId != again.signalList[0].signalId);
        QVERIFY2(persistence.importRecord(again, options, "signals/ptbxl/12.h5", &error), qPrintable(error));

        PersistenceCounts counts;
        QVERIFY2(persistence.verify("PTB-XL", "12", first.signalList[0].importFingerprint, &counts, &error),
                 qPrintable(error));
        QCOMPARE(counts.signalCount, 1);
        QCOMPARE(counts.provenanceCount, 1);
        QCOMPARE(counts.splitRows, 1);
        QCOMPARE(counts.splitFold, 8);

        // Противоречивый fold того же пациента отклоняется триггером, транзакция откатывается.
        auto conflict = adapter.buildRecord(QStringLiteral(ELTA_PTBXL_ROOT), 200, "hr", 0, 5000, &error);
        QVERIFY2(!conflict.signalList.empty(), qPrintable(error));
        conflict.ref.sourceRecordKey = "99999";
        conflict.membership->fold = 7;
        conflict.membership->partition = "TRAIN";
        QVERIFY(!persistence.importRecord(conflict, options, "signals/ptbxl/conflict.h5", &error));
        QVERIFY(error.contains("conflicting folds"));
#endif
    }

    void test_mass_metadata_batch_and_import_invariants()
    {
#if !defined(ELTA_PTBXL_ROOT)
        QSKIP("PTB-XL 1.0.3 not available");
#else
        if (!qEnvironmentVariableIsSet("ELTA_TEST_PGDATABASE")) QSKIP("PostgreSQL not configured");
        const QString root = QStringLiteral(ELTA_PTBXL_ROOT);
        PtbxlAdapter adapter;
        QString error;
        QVector<int> ids;
        for (int i = 1; i <= 20; ++i) ids << i;
        for (int i = 100; i <= 119; ++i) ids << i;

        // Один долгоживущий процесс на 40 записей × 2 представления.
        QVector<EcgIrRecord> hr, lr;
        QVERIFY2(adapter.buildRecords(root, ids, "hr", 0, 5000, &hr, &error), qPrintable(error));
        QVERIFY2(adapter.buildRecords(root, ids, "lr", 0, 1000, &lr, &error), qPrintable(error));
        QCOMPARE(hr.size(), ids.size());
        QCOMPARE(lr.size(), ids.size());

        QMap<QString, int> patientFold;
        QSet<QByteArray> fingerprints;
        for (qsizetype i = 0; i < ids.size(); ++i) {
            const auto& h = hr[i];
            const auto& l = lr[i];
            QCOMPARE(h.ref.sourceRecordKey, QString::number(ids[i]));
            QCOMPARE(h.signalList[0].sampleCount, qint64(5000));
            QCOMPARE(*h.signalList[0].nativeFs, 500.0);
            QCOMPARE(l.signalList[0].sampleCount, qint64(1000));
            QCOMPARE(*l.signalList[0].nativeFs, 100.0);
            QCOMPARE(h.channels.size(), std::size_t(12));
            QCOMPARE(l.channels.size(), std::size_t(12));
            QVERIFY(!h.annotations.empty());
            QVERIFY(!h.annotations[0].sampleIndex.has_value());
            QVERIFY(h.membership.has_value());
            QVERIFY(l.membership.has_value());
            QCOMPARE(h.membership->subjectKey, l.membership->subjectKey);
            QCOMPARE(h.membership->fold, l.membership->fold);
            const auto it = patientFold.constFind(h.membership->subjectKey);
            if (it != patientFold.constEnd()) QCOMPARE(it.value(), h.membership->fold);
            patientFold.insert(h.membership->subjectKey, h.membership->fold);
            fingerprints.insert(h.signalList[0].importFingerprint);
            QVERIFY(h.signalList[0].importFingerprint != l.signalList[0].importFingerprint);
            QCOMPARE(h.ref.sourceSha256, l.ref.sourceSha256);
        }
        QCOMPARE(fingerprints.size(), ids.size());

        EltaPersistence persistence;
        QVERIFY2(persistence.clean("PTB-XL mass", &error), qPrintable(error));
        PersistenceOptions options;
        options.datasetName = "PTB-XL mass";
        options.datasetVersion = "1.0.3";
        QTemporaryDir dir;
        QString firstHrUri;
        int imported = 0;
        for (int i = 0; i < 10; ++i) {
            for (const auto* variant : {"hr", "lr"}) {
                const auto& ir = QString(variant) == "hr" ? hr[i] : lr[i];
                QString h5;
                QVERIFY2(writeHdf5(ir, root, dir, variant, &h5, &error), qPrintable(error));
                if (i == 0 && QString(variant) == "hr") firstHrUri = h5;
                QVERIFY2(persistence.importRecord(ir, options, h5, &error), qPrintable(error));
                PersistenceCounts counts;
                QVERIFY2(persistence.verify(options.datasetName, ir.ref.sourceRecordKey,
                                            ir.signalList[0].importFingerprint, &counts, &error),
                         qPrintable(error));
                QCOMPARE(counts.channels, 12);
                QCOMPARE(counts.provenanceCount, 1);
                QCOMPARE(counts.splitFold, ir.membership->fold);
                QCOMPARE(counts.splitSubjectKey, ir.membership->subjectKey);
                QVERIFY(QFile::exists(counts.storageUri));
                ++imported;
            }
        }
        QCOMPARE(imported, 20);

        // Свежий повторный импорт не создаёт дубликатов сигнала/provenance.
        const auto fresh = adapter.buildRecord(root, 1, "hr", 0, 5000, &error);
        QVERIFY2(!fresh.signalList.empty(), qPrintable(error));
        QVERIFY2(persistence.importRecord(fresh, options, firstHrUri, &error),
                 qPrintable(error));
        PersistenceCounts counts;
        QVERIFY2(persistence.verify(options.datasetName, "1",
                                    hr[0].signalList[0].importFingerprint, &counts, &error),
                 qPrintable(error));
        QCOMPARE(counts.signalCount, 1);
        QCOMPARE(counts.provenanceCount, 1);
        QCOMPARE(counts.splitRows, 1);
#endif
    }
};

QObject* createPtbxlSliceTest() { return new PtbxlSliceTest; }
#include "test_ptbxl_slice.moc"
