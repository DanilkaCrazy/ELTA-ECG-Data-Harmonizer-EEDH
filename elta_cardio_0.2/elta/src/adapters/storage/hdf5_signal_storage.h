#pragma once
#include "ports/signal_storage.h"

// Реализация ISignalStorage поверх PostgreSQL-каталога и HDF5.
class Hdf5SignalStorage : public ISignalStorage
{
public:
    explicit Hdf5SignalStorage(QString catalogScript = QStringLiteral(ELTA_WORKSPACE_CATALOG_SCRIPT));
    bool readBlock(const SignalReadRequest& request, SignalReadResult* result,
                   QString* error) override;

private:
    QString m_catalogScript;
};
