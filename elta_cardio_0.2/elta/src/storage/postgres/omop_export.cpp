#include "storage/postgres/omop_export.h"

OmopExportBatch buildOmopExport(const QVector<OmopClinicalFact>& facts, const QString& cdmProfile)
{
    OmopExportBatch batch;
    batch.statements << QString("-- ELTA OMOP export, profile %1; official OHDSI DDL schema").arg(cdmProfile);
    for (const auto& fact : facts) {
        if (fact.personId <= 0 || fact.conceptId <= 0 || !fact.date.isValid()) continue;
        if (fact.domain == "MEASUREMENT") {
            batch.statements << "INSERT INTO measurement (person_id, measurement_concept_id, "
                                "measurement_date, value_as_number, unit_concept_id, measurement_event_id, "
                                "meas_event_field_concept_id, measurement_type_concept_id) "
                                "VALUES ($1, $2, $3, $4, $5, $6, $7, $8)";
            batch.parameters << fact.personId << fact.conceptId << fact.date.toString(Qt::ISODate)
                              << (fact.value.has_value() ? QVariant(*fact.value) : QVariant())
                              << (fact.unitConceptId.has_value() ? QVariant(*fact.unitConceptId) : QVariant())
                              << (fact.eventId.has_value() ? QVariant(*fact.eventId) : QVariant())
                              << (fact.eventFieldConceptId.has_value() ? QVariant(*fact.eventFieldConceptId) : QVariant())
                              << 32817; // OMOP type concept: EHR recorded
        } else if (fact.domain == "CONDITION") {
            batch.statements << "INSERT INTO condition_occurrence (person_id, condition_concept_id, "
                                "condition_start_date, condition_type_concept_id) VALUES ($1, $2, $3, $4)";
            batch.parameters << fact.personId << fact.conceptId << fact.date.toString(Qt::ISODate) << 32817;
        } else if (fact.domain == "OBSERVATION") {
            batch.statements << "INSERT INTO observation (person_id, observation_concept_id, "
                                "observation_date, value_as_string, observation_type_concept_id) "
                                "VALUES ($1, $2, $3, $4, $5)";
            batch.parameters << fact.personId << fact.conceptId << fact.date.toString(Qt::ISODate)
                              << (fact.value.has_value() ? QString::number(*fact.value) : QString()) << 32817;
        }
        // ECG-специфические аннотации remainder exporter в elta.* — не в стандартные таблицы.
    }
    return batch;
}
