#include <QtTest>
#include "storage/postgres/omop_export.h"

class OmopExportTest : public QObject
{
    Q_OBJECT
private slots:
    void test_domain_split_and_bound_values()
    {
        OmopClinicalFact qt;
        qt.personId = 42;
        qt.conceptId = 3001234;
        qt.domain = "MEASUREMENT";
        qt.date = QDate(2026, 12, 17);
        qt.value = 420.0;
        qt.unitConceptId = 8582;
        qt.eventId = 5001;
        qt.eventFieldConceptId = 44818702;
        OmopClinicalFact af;
        af.personId = 42;
        af.conceptId = 313217;
        af.domain = "CONDITION";
        af.date = QDate(2026, 12, 17);
        const auto batch = buildOmopExport({qt, af}, "5.5");
        const QString joined = batch.statements.join("\n");
        QVERIFY(joined.contains("INSERT INTO measurement"));
        QVERIFY(joined.contains("INSERT INTO condition_occurrence"));
        QVERIFY(joined.contains("meas_event_field_concept_id"));
        QVERIFY(joined.contains("measurement_type_concept_id"));
        QVERIFY(joined.contains("$1"));
        QVERIFY(!joined.contains("CURRENT_DATE"));
        QVERIFY(!joined.contains("VALUES (/*"));
        QVERIFY(batch.parameters.contains(QVariant(42)));
        QVERIFY(batch.parameters.contains(QVariant(420.0)));
        QVERIFY(batch.parameters.contains(QVariant(QString("2026-12-17"))));
    }

    void test_profile_54_marker()
    {
        const auto batch = buildOmopExport({}, "5.4");
        QVERIFY(batch.statements.first().contains("profile 5.4"));
        QVERIFY(batch.statements.size() == 1);
    }
};

QObject* createOmopExportTest() { return new OmopExportTest; }
#include "test_omop_export.moc"
