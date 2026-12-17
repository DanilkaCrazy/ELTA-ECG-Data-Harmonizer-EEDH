#include "storage/postgres/omop_export.h"

QStringList buildOmopExport(const EcgIrRecord& record, const QString& cdmProfile)
{
    QStringList out;
    out << QString("-- ELTA OMOP export, profile %1").arg(cdmProfile);
    for (const auto& signal : record.signalList) {
        if (!signal.omopProcedureOccurrenceId.has_value()) continue;
        // A PROCEDURE_OCCURRENCE is never fabricated: only an existing id is referenced.
        const qint64 procedureId = *signal.omopProcedureOccurrenceId;
        for (const auto& annotation : record.annotations) {
            if (!annotation.targetStandardConceptId.has_value()) continue;
            out << QString("INSERT INTO omop.measurement (person_id, measurement_concept_id, "
                           "measurement_date, value_as_number, measurement_event_id, meas_event_field_concept_id) "
                           "VALUES (/* person */ $1, %2, CURRENT_DATE, 0, %3, /* procedure field concept */ $2)")
                       .arg(*annotation.targetStandardConceptId)
                       .arg(procedureId);
        }
    }
    return out;
}
