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

struct OmopStatement {
    QString sql;
    QVariantList parameters;
};

struct OmopExportBatch {
    QString profile;
    QVector<OmopStatement> statements;
};

// conceptDomainById: concept_id → domain_id из локального снимка словаря.
// Факт отклоняется, если заявленный домен не совпадает со словарём.
OmopExportBatch buildOmopExport(const QVector<OmopClinicalFact>& facts,
                                const QString& cdmProfile,
                                const QHash<qint64, QString>& conceptDomainById = {});
