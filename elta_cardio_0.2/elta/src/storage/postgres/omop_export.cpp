#include "storage/postgres/omop_export.h"

OmopExportBatch buildOmopExport(const QVector<OmopClinicalFact>& facts,
                                const QString& cdmProfile,
                                const QHash<qint64, QString>& conceptDomainById)
{
    OmopExportBatch batch;
    batch.profile = cdmProfile;
    for (const auto& fact : facts) {
        if (fact.personId <= 0 || fact.conceptId <= 0 || !fact.date.isValid()) continue;
        if (!conceptDomainById.isEmpty() &&
            conceptDomainById.value(fact.conceptId, "UNKNOWN").compare(fact.domain, Qt::CaseInsensitive) != 0)
            continue;

        OmopStatement statement;
        const qint64 typeConcept = 32817; // EHR record — подлежит проверке по словарю
        if (fact.domain == "MEASUREMENT") {
            statement.sql = "INSERT INTO measurement (person_id, measurement_concept_id, "
                            "measurement_date, value_as_number, unit_concept_id, measurement_event_id, "
                            "meas_event_field_concept_id, measurement_type_concept_id) "
                            "VALUES ($1, $2, $3, $4, $5, $6, $7, $8)";
            statement.parameters << fact.personId << fact.conceptId << fact.date.toString(Qt::ISODate)
                                  << (fact.value.has_value() ? QVariant(*fact.value) : QVariant())
                                  << (fact.unitConceptId.has_value() ? QVariant(*fact.unitConceptId) : QVariant())
                                  << (fact.eventId.has_value() ? QVariant(*fact.eventId) : QVariant())
                                  << (fact.eventFieldConceptId.has_value() ? QVariant(*fact.eventFieldConceptId) : QVariant())
                                  << typeConcept;
        } else if (fact.domain == "CONDITION") {
            statement.sql = "INSERT INTO condition_occurrence (person_id, condition_concept_id, "
                            "condition_start_date, condition_type_concept_id) VALUES ($1, $2, $3, $4)";
            statement.parameters << fact.personId << fact.conceptId << fact.date.toString(Qt::ISODate) << typeConcept;
        } else if (fact.domain == "OBSERVATION") {
            statement.sql = "INSERT INTO observation (person_id, observation_concept_id, "
                            "observation_date, value_as_string, observation_type_concept_id) "
                            "VALUES ($1, $2, $3, $4, $5)";
            statement.parameters << fact.personId << fact.conceptId << fact.date.toString(Qt::ISODate)
                                  << (fact.value.has_value() ? QString::number(*fact.value) : QString()) << typeConcept;
        } else {
            continue;
        }
        // Профиль CDM влияет на экспорт: в 5.4 не пишем поле meas_event_field_concept_id.
        if (cdmProfile == "5.4" && statement.sql.contains("meas_event_field_concept_id")) {
            statement.sql.remove(", meas_event_field_concept_id");
            statement.sql.replace("$7, $8", "$7");
            statement.parameters.removeAt(6);
        }
        batch.statements << statement;
    }
    return batch;
}
