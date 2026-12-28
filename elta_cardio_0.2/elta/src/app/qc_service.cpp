#include "app/qc_service.h"

void QcService::bind(IRecordRepository* repo, ISignalStorage* storage, bool integrated)
{
    m_repo = repo;
    m_storage = storage;
    m_integrated = integrated;
    m_reports.clear();
    m_byKey.clear();
}

void QcService::save(const QcReport& report)
{
    m_reports.append(report);
}

void QcService::runCurrent(int maxRecords)
{
    m_reports.clear();
    m_byKey.clear();
    if (!m_repo) return;
    const auto summaries = m_repo->summaries();
    const int count = std::min<int>(maxRecords, summaries.size());
    for (int i = 0; i < count; ++i) {
        const auto& s = summaries[i];
        if (!s.storageAvailable) continue;
        EcgRecord r;
        r.sourceKey = s.sourceKey;
        r.datasetId = s.datasetName;
        r.signal.nativeFs = s.nativeFs;
        if (m_integrated && m_storage) {
            const double fs = std::max(1.0, s.nativeFs);
            SignalReadRequest req;
            req.sourceKey = s.sourceKey;
            req.startSample = 0;
            req.sampleCount = qint64(std::min(10.0, double(s.sampleCount) / fs) * fs);
            SignalReadResult block;
            if (!m_storage->readBlock(req, &block, nullptr)) continue;
            r.signal.nativeFs = block.samplingRateHz;
            r.signal.channels = block.samples;
            r.totalSamples = block.totalSamples;
            for (const auto& name : block.channelNames) {
                Channel ch;
                ch.canonicalLead = name;
                ch.sourceName = name;
                r.channels << ch;
            }
        } else {
            QString error;
            if (!m_repo->loadSignal(s.sourceKey, &r, &error)) continue;
        }
        RealQcProfile profile = m_profile;
        if (s.channelCount > 0 && s.channelCount != profile.expectedLeads)
            profile.expectedLeads = 0; // не штрафовать записи с другим числом отведений
        const QcReport report = analyzeRealSignalQc(r, profile);
        m_reports << report;
        m_byKey.insert(s.sourceKey, report);
    }
}
