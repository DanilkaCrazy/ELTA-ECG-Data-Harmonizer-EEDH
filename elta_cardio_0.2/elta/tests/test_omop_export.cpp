#include <QtTest>
#include "storage/postgres/omop_export.h"

class OmopExportTest : public QObject
{
    Q_OBJECT
private slots:
    void test_measurement_links_to_procedure()
    {
        EcgIrRecord record;
        record.ref.sourceRecordKey = "00001";
        EcgSignal signal;
        signal.omopProcedureOccurrenceId = 5001;
        signal.nativeFs = 500.0;
        record.signalList.push_back(signal);
        EcgAnnotation qt;
        qt.level = AnnotationLevel::Record;
        qt.sourceCode = "QT";
        qt.targetStandardConceptId = 12345;
        record.annotations.push_back(qt);
        const QStringList sql = buildOmopExport(record, "5.5");
        QString joined = sql.join("\n");
        QVERIFY(joined.contains("INSERT INTO omop.measurement"));
        QVERIFY(joined.contains("measurement_event_id"));
        QVERIFY(joined.contains("meas_event_field_concept_id"));
        QVERIFY(joined.contains("5001"));
        QVERIFY(!joined.contains("INSERT INTO omop.procedure_occurrence"));
    }

    void test_profile_54_and_no_fabricated_procedure()
    {
        EcgIrRecord record;
        record.ref.sourceRecordKey = "100";
        EcgSignal signal;
        record.signalList.push_back(signal);
        const QStringList sql = buildOmopExport(record, "5.4");
        QString joined = sql.join("\n");
        QVERIFY(joined.contains("profile 5.4"));
        QVERIFY(!joined.contains("INSERT INTO omop.procedure_occurrence"));
    }
};

QObject* createOmopExportTest() { return new OmopExportTest; }
#include "test_omop_export.moc"
