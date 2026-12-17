#include <QtTest>
#include "core/domain/ecg_ir.h"

class EcgIrTest : public QObject
{
    Q_OBJECT
private slots:
    void test_multiple_signals_per_record()
    {
        EcgIrRecord record;
        record.ref.datasetId = QUuid::createUuid();
        record.ref.sourceRecordKey = "100";
        record.representation = SourceRepresentation::NativeDigital;
        EcgSignal source;
        source.origin = SignalOrigin::Source;
        source.sampleRepresentation = SampleRepresentation::PhysicalFloat32;
        source.nativeFs = 360.0;
        EcgSignal derived;
        derived.origin = SignalOrigin::Derived;
        derived.sampleRepresentation = SampleRepresentation::PhysicalFloat32;
        derived.nativeFs = 500.0;
        record.signalList = {source, derived};
        QCOMPARE(record.signalList.size(), 2);
        QCOMPARE(toDbString(record.signalList[0].origin), QString("SOURCE"));
        QCOMPARE(toDbString(record.signalList[1].origin), QString("DERIVED"));
    }

    void test_unknown_fs_is_nullable()
    {
        EcgSignal signal;
        QVERIFY(!signal.nativeFs.has_value());
        QCOMPARE(toDbString(signal.sampleRepresentation), QString("PHYSICAL_FLOAT32"));
    }

    void test_beat_annotation_is_not_diagnosis()
    {
        EcgAnnotation beat;
        beat.level = AnnotationLevel::Beat;
        beat.sourceCode = "V";
        beat.status = MappingStatus::Unmapped;
        QCOMPARE(toDbString(beat.level), QString("BEAT"));
        QCOMPARE(beat.sourceCode, QString("V"));
        QCOMPARE(beat.status, MappingStatus::Unmapped);
    }

    void test_split_membership()
    {
        DatasetSplit split;
        split.name = "PTB-XL-official";
        SplitMembership member;
        member.subjectKey = "patient_001";
        member.fold = 1;
        member.partition = "TRAIN";
        QCOMPARE(split.name, QString("PTB-XL-official"));
        QCOMPARE(member.partition, QString("TRAIN"));
    }
};

QObject* createEcgIrTest() { return new EcgIrTest; }
#include "test_ecg_ir.moc"
