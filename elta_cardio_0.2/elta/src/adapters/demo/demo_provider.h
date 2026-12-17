#pragma once
#include "ports/ports.h"

class DemoRecordRepository : public IRecordRepository
{
public:
    QVector<EcgRecord> records() const override;
    bool removeByKey(const QString& key) override;
private:
    mutable QVector<EcgRecord> m_records;
};
