#pragma once
#include "ports/ports.h"
#include "app/app_state.h"

class DemoRecordRepository;
class RealRecordRepository;

// Единая точка доступа GUI к данным: в демо-режиме читает demo_provider,
// в интегрированном — реальный контур PostgreSQL + HDF5.
// Страницы не знают о Presence/отсутствии БД и не переключают репозитории вручную.
class WorkspaceRepository : public IRecordRepository
{
public:
    WorkspaceRepository(DemoRecordRepository* demo, RealRecordRepository* real,
                        QSharedPointer<AppState> state);

    QVector<EcgRecord> records() const override;
    QVector<RecordSummary> summaries() const override;
    QVector<DatasetInfo> datasets() const override;
    bool loadSignal(const QString& key, EcgRecord* out, QString* error) const override;
    bool removeByKey(const QString& key) override;

    bool isIntegrated() const { return m_state->mode == WorkspaceMode::Integrated; }
    QString backendError() const { return m_state->backendError; }
    WorkspaceStatus checkStatus(QString* error = nullptr, int* missingHdf5 = nullptr) const;

private:
    IRecordRepository* active() const;

    DemoRecordRepository* m_demo;
    RealRecordRepository* m_real;
    QSharedPointer<AppState> m_state;
};
