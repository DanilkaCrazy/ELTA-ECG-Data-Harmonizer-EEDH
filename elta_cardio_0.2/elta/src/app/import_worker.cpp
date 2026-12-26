#include "app/import_worker.h"
#include "app/import_service.h"

ImportWorker::ImportWorker(ImportService* service, QObject* parent)
    : QObject(parent), m_service(service)
{
    connect(m_service, &ImportService::progress, this, &ImportWorker::progress,
            Qt::DirectConnection);
}

void ImportWorker::start(const ImportRequest& request)
{
    ImportOutcome outcome;
    QString error;
    const bool ok = m_service->importBatch(request, &outcome, &error);
    emit finished(ok, outcome.imported, outcome.failed, outcome.cancelled, outcome.errors, error);
}

void ImportWorker::cancel()
{
    m_service->cancel();
}

#include "import_worker.moc"
