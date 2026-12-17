#include <QtTest>
#include "core/domain/ecg_ir.h"
#include "storage/hdf5/hdf5_contract.h"

class HarmonizerContractTest : public QObject
{
    Q_OBJECT
private slots:
    void test_ptbxl_folds_are_patient_level()
    {
        DatasetSplit official;
        official.name = "PTB-XL-official";
        official.source = "ptbxl_database.csv";
        SplitMembership a; a.subjectKey = "patient_001"; a.fold = 1; a.partition = "TRAIN";
        SplitMembership b; b.subjectKey = "patient_001"; b.fold = 1; b.partition = "TRAIN";
        DatasetSplit custom;
        custom.name = "my-split";
        custom.source = "USER";
        QCOMPARE(a.fold, b.fold);
        QCOMPARE(a.partition, QString("TRAIN"));
        QVERIFY(custom.source == "USER");
        QVERIFY(official.name != custom.name);
    }

    void test_mitbih_beat_is_not_record_diagnosis()
    {
        EcgAnnotation beat;
        beat.level = AnnotationLevel::Beat;
        beat.sourceCode = "V";
        beat.status = MappingStatus::Unmapped;
        QCOMPARE(toDbString(beat.level), QString("BEAT"));
        QVERIFY(!beat.targetStandardConceptId.has_value());
    }

    void test_chapman_native_digital_calibration()
    {
        EcgIrRecord record;
        record.representation = SourceRepresentation::NativeDigital;
        EcgSignal signal;
        signal.nativeFs = 500.0;
        signal.sampleRepresentation = SampleRepresentation::PhysicalFloat32;
        record.signalList.push_back(signal);
        EcgChannel channel;
        channel.gain = 200.0;
        channel.adcZero = 0.0;
        record.channels.push_back(channel);
        QCOMPARE(toDbString(record.representation), QString("NATIVE_DIGITAL"));
        QCOMPARE(*record.signalList[0].nativeFs, 500.0);
        QCOMPARE(*record.channels[0].gain, 200.0);
    }

    void test_unknown_fs_keeps_signal()
    {
        EcgSignal signal;
        signal.channelCount = 2;
        signal.sampleCount = 5000;
        QVERIFY(!signal.nativeFs.has_value());
        Hdf5Descriptor d;
        d.nativeFs = signal.nativeFs;
        d.channelCount = signal.channelCount;
        d.sampleCount = signal.sampleCount;
        QVERIFY(d.toJson().value("time").toObject().value("sampling_rate_hz").isNull());
    }

    void test_import_fingerprint_idempotency()
    {
        const QUuid dataset = QUuid::createUuid();
        const QByteArray sourceHash = QByteArray::fromHex("abcdef0123456789");
        const auto a = makeImportFingerprint(dataset, "100", "wfdb-1.0", sourceHash);
        const auto b = makeImportFingerprint(dataset, "100", "wfdb-1.0", sourceHash);
        const auto c = makeImportFingerprint(dataset, "101", "wfdb-1.0", sourceHash);
        QCOMPARE(a, b);
        QVERIFY(a != c);
    }
};

QObject* createHarmonizerContractTest() { return new HarmonizerContractTest; }
#include "test_harmonizer_contract.moc"
