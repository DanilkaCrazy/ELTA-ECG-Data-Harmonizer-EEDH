#pragma once
#include "core/domain/ecg_ir.h"

struct OmopClinicalFact {
    qint64 personId = 0;
    qint64 conceptId = 0;
    QString domain = "MEASUREMENT"; // MEASUREMENT | CONDITION | OBSERVATION
    QDate date;
    std::optional<double> value;
    std::optional<qint64> unitConceptId;
    std::optional<qint64> eventId;
    std::optional<qint64> eventFieldConceptId;
};

struct OmopExportBatch {
    QStringList statements;
    QVariantList parameters;
};

// Domain-aware export: only facts whose target concept belongs to the given OMOP domain
// are written to that domain table. Values are returned as bound parameters.
OmopExportBatch buildOmopExport(const QVector<OmopClinicalFact>& facts, const QString& cdmProfile);
