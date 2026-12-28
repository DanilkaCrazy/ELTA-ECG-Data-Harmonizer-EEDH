#pragma once
#include "ports/ports.h"
#include "ports/signal_storage.h"
#include "analysis/qc/real_qc_engine.h"

// Реальный QC-сервис: анализирует окна сигналов из хранилища и хранит отчёты.
class QcService : public IQcStore
{
public:
    void bind(IRecordRepository* repo, ISignalStorage* storage, bool integrated);
    void setProfile(const RealQcProfile& profile) { m_profile = profile; }
    RealQcProfile profile() const { return m_profile; }
    void runCurrent(int maxRecords = 25);
    QVector<QcReport> reports() const override { return m_reports; }
    void save(const QcReport& report) override;

private:
    IRecordRepository* m_repo = nullptr;
    ISignalStorage* m_storage = nullptr;
    bool m_integrated = false;
    RealQcProfile m_profile;
    QVector<QcReport> m_reports;
    QHash<QString, QcReport> m_byKey;
};
