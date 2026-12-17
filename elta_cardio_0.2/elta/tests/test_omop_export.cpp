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
        QCOMPARE(batch.profile, QString("5.5"));
        QVERIFY(batch.statements.size() == 2);
        const QString joined = batch.statements[0].sql + "\n" + batch.statements[1].sql;
        QVERIFY(joined.contains("INSERT INTO measurement"));
        QVERIFY(joined.contains("INSERT INTO condition_occurrence"));
        QVERIFY(joined.contains("meas_event_field_concept_id"));
        QVERIFY(joined.contains("measurement_type_concept_id"));
        QVERIFY(!joined.contains("CURRENT_DATE"));
        for (const auto& st : batch.statements) {
            const int placeholders = st.sql.count('$');
            QCOMPARE(st.parameters.size(), placeholders);
        }
        QVERIFY(batch.statements[0].parameters.contains(QVariant(42)));
        QVERIFY(batch.statements[0].parameters.contains(QVariant(420.0)));
        QVERIFY(batch.statements[0].parameters.contains(QVariant(QString("2026-12-17"))));
    }

    void test_concept_domain_validation()
    {
        OmopClinicalFact fact;
        fact.personId = 42;
        fact.conceptId = 313217;
        fact.domain = "MEASUREMENT"; // неверно: словарь говорит CONDITION
        fact.date = QDate(2026, 12, 17);
        const auto batch = buildOmopExport({fact}, "5.5", {{313217, "Condition"}});
        QVERIFY(batch.statements.isEmpty());
    }

    void test_profile_54_changes_statement()
    {
        OmopClinicalFact qt;
        qt.personId = 42;
        qt.conceptId = 3001234;
        qt.domain = "MEASUREMENT";
        qt.date = QDate(2026, 12, 17);
        qt.value = 420.0;
        const auto batch = buildOmopExport({qt}, "5.4");
        QCOMPARE(batch.profile, QString("5.4"));
        QVERIFY(batch.statements.size() == 1);
        QVERIFY(!batch.statements[0].sql.contains("meas_event_field_concept_id"));
        QCOMPARE(batch.statements[0].parameters.size(), batch.statements[0].sql.count('$'));
    }
};

QObject* createOmopExportTest() { return new OmopExportTest; }
#include "test_omop_export.moc"
