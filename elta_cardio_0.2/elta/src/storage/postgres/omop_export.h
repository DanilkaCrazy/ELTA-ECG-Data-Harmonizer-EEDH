#pragma once
#include "core/domain/ecg_ir.h"

// Builds parameterized SQL statements (values inlined for the contract test's readability).
// The production path must use bound parameters; only the statement shape is contractual here.
QStringList buildOmopExport(const EcgIrRecord& record, const QString& cdmProfile);
