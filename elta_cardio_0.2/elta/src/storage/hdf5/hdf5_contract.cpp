#include "storage/hdf5/hdf5_contract.h"
#include <QJsonArray>

QJsonObject Hdf5Descriptor::toJson() const
{
    QJsonObject root;
    root["record_key"] = recordKey;
    root["storage_uri"] = storageUri;
    root["data_path"] = dataPath;
    root["start_time"] = startTime.isEmpty() ? QJsonValue::Null : QJsonValue(startTime);
    root["allow_non_finite"] = allowNonFinite;
    root["channel_count"] = channelCount;
    root["sample_count"] = sampleCount;
    QJsonObject time;
    if (nativeFs.has_value()) time["sampling_rate_hz"] = *nativeFs;
    else time["sampling_rate_hz"] = QJsonValue::Null;
    time["axis_order"] = axisOrder;
    root["time"] = time;
    QJsonObject signal;
    signal["sample_representation"] = toDbString(sampleRepresentation);
    root["signal"] = signal;
    QJsonObject channels;
    channels["lead_names"] = QJsonArray::fromStringList(leadNames);
    channels["units"] = QJsonArray::fromStringList(units);
    QJsonArray g, z, a;
    for (double v : gains) g << v;
    for (double v : adcZero) z << v;
    for (bool v : availability) a << v;
    channels["gain"] = g;
    channels["adc_zero"] = z;
    channels["availability"] = a;
    root["channels"] = channels;
    QJsonObject prov;
    prov["source_dataset"] = sourceDataset;
    prov["adapter_version"] = adapterVersion;
    prov["representation"] = representation;
    prov["processing_history"] = processingHistory;
    root["provenance"] = prov;
    return root;
}
