#ifndef STATISTICS_ANALYZER_H
#define STATISTICS_ANALYZER_H

#include "MeasurementRepository.h"

class IMeasurementConsumer {
public:
    virtual ~IMeasurementConsumer() = default;

    virtual void consume(const StoredMeasurement& measurement) = 0;
};

#endif // !STATISTICS_ANALYZER_H
