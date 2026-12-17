#include "adapters/demo/demo_provider.h"
#include <cmath>
#include <algorithm>

QVector<EcgRecord> DemoRecordRepository::records() const
{
    if (!m_records.isEmpty()) return m_records;
    QVector<EcgRecord> out;
    const QStringList datasets{"Chapman-Shaoxing", "MIT-BIH", "PTB-XL"};
    const QStringList leads{"I", "II", "III", "aVR", "aVL", "aVF", "V1", "V2", "V3", "V4", "V5", "V6"};
    for (int n = 0; n < 12; ++n) {
        EcgRecord r;
        r.sourceKey = QString("ECG%1").arg(n + 1, 5, 10, QChar('0'));
        r.datasetId = datasets[n % datasets.size()];
        r.sourcePath = "demo://" + r.sourceKey;
        r.signal.nativeFs = 500.0;
        r.signal.channels.resize(leads.size());
        r.channels.resize(leads.size());
        for (int c = 0; c < leads.size(); ++c) {
            r.channels[c].index = c;
            r.channels[c].sourceName = leads[c];
            r.channels[c].canonicalLead = leads[c];
            r.channels[c].unit = "мВ";
            r.channels[c].gain = 200.0;
            r.channels[c].adcZero = 0.0;
            r.signal.channels[c].resize(5000);
            for (int s = 0; s < 5000; ++s) {
                const double t = s / 500.0;
                r.signal.channels[c][s] = static_cast<float>(
                    0.12 * std::sin(2.0 * M_PI * 1.0 * t + c * 0.2)
                    + 0.02 * std::sin(2.0 * M_PI * 7.0 * t + c));
            }
        }
        out << r;
    }
    m_records = out;
    return m_records;
}

bool DemoRecordRepository::removeByKey(const QString& key)
{
    records();
    const int before = m_records.size();
    m_records.erase(std::remove_if(m_records.begin(), m_records.end(),
                                   [&](const EcgRecord& r) { return r.sourceKey == key; }), m_records.end());
    return m_records.size() < before;
}
