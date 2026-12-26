#include "app/workspace_repository.h"
#include "adapters/demo/demo_provider.h"
#include "adapters/postgres/real_record_repository.h"

WorkspaceRepository::WorkspaceRepository(DemoRecordRepository* demo, RealRecordRepository* real,
                                         QSharedPointer<AppState> state)
    : m_demo(demo), m_real(real), m_state(std::move(state)) {}

IRecordRepository* WorkspaceRepository::active() const
{
    return isIntegrated() ? static_cast<IRecordRepository*>(m_real)
                          : static_cast<IRecordRepository*>(m_demo);
}

QVector<EcgRecord> WorkspaceRepository::records() const
{
    return active()->records();
}

QVector<RecordSummary> WorkspaceRepository::summaries() const
{
    return active()->summaries();
}

QVector<DatasetInfo> WorkspaceRepository::datasets() const
{
    return active()->datasets();
}

bool WorkspaceRepository::loadSignal(const QString& key, EcgRecord* out, QString* error) const
{
    return active()->loadSignal(key, out, error);
}

bool WorkspaceRepository::removeByKey(const QString& key)
{
    return active()->removeByKey(key);
}

WorkspaceStatus WorkspaceRepository::checkStatus(QString* error, int* missingHdf5) const
{
    if (missingHdf5) *missingHdf5 = 0;
    if (!isIntegrated()) return WorkspaceStatus::Connected;
    QString err;
    QVector<RecordSummary> rows;
    if (!m_real->fetchSummaries(&rows, &err, missingHdf5)) {
        if (error) *error = err;
        return err.startsWith("PG_UNAVAILABLE") ? WorkspaceStatus::Disconnected
                                                : WorkspaceStatus::Error;
    }
    return rows.isEmpty() ? WorkspaceStatus::Empty : WorkspaceStatus::Connected;
}
