#pragma once
#include "ports/ports.h"

class DemoRecordRepository : public IRecordRepository
{
public:
    QVector<EcgRecord> records() const override;
};
