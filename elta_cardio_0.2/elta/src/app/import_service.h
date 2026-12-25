#pragma once
#include <QObject>
#include "ports/ports.h"
#include "core/domain/ecg_ir.h"

class WfdbAdapter;

// Единый сервис импорта: адаптер -> ECG-IR -> HDF5 -> PostgreSQL.
// GUI не обращается ни к форматам, ни к SQL напрямую.
class ImportService : public QObject, public IImportService
{
    Q_OBJECT
public:
    explicit ImportService(QObject* parent = nullptr);
    bool importBatch(const ImportRequest& request, ImportOutcome* out, QString* error) override;

signals:
    void progress(int done, int total, const QString& message);

private:
    bool importOne(const EcgIrRecord& ir, const WfdbAdapter& wfdb,
                   const ImportRequest& request, const QString& h5Root,
                   ImportOutcome* out, QStringList* errors);
};
