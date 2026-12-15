#include "domain/types.h"

double EcgRecord::duration() const
{
    if (signal.nativeFs <= 0.0 || signal.channels.isEmpty())
        return 0.0;
    return static_cast<double>(signal.channels.first().size()) / signal.nativeFs;
}

double calibrate(double digital, double gain, double adcZero)
{
    if (!std::isfinite(gain) || !std::isfinite(adcZero) || gain <= 0.0)
        return qSNaN();
    return (digital - adcZero) / gain;
}
