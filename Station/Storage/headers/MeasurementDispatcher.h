#ifndef MEASUREMENT_DISPATCHER_H
#define MEASUREMENT_DISPATCHER_H

#include "Protocol.h"
#include <expected>

using MeasurementId = int64_t;

struct StoredMeasurement {
    MeasurementId id;
    MeasurementEnvelope envelope;
};

class IMeasurementDispatcher {
public:
    virtual ~IMeasurementDispatcher() = default;

    virtual std::expected<void, std::string_view>
        enqueue(StoredMeasurement measurement) = 0;
};

#endif // !MEASUREMENT_DISPATCHER_H
