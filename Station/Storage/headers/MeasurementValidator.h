#ifndef MEASUREMENT_VALIDATOR_H
#define MEASUREMENT_VALIDATOR_H

#include "Protocol.h"

struct ValidationResult {
    bool valid{};
    std::string_view error;
};

class IMeasurementValidator {
public:
    virtual ~IMeasurementValidator() = default;

    virtual ValidationResult validate(const MeasurementEnvelope&) const = 0;
};

class MeasurementValidator final : public IMeasurementValidator {
public:
    ValidationResult validate(const MeasurementEnvelope&) const override;

private:
    ValidationResult validateMeasurement(const CsiMeasurement&) const;
    ValidationResult validateMeasurement(const WifiSnapshot&) const;
    ValidationResult validateMeasurement(const MgmtMeasurement&) const;
};


#endif // !DEBUG
