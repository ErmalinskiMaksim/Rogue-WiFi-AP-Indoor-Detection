#include "MeasurementValidator.h"

ValidationResult MeasurementValidator::validate(
        const MeasurementEnvelope& envelope) const {
    return std::visit(
        [this](const auto& measurement) {
            return validateMeasurement(measurement);
        },
        envelope.measurement
    );
}

ValidationResult MeasurementValidator::validateMeasurement(
        const CsiMeasurement& measurement) const {

}

ValidationResult MeasurementValidator::validateMeasurement(
    const WifiSnapshot& measurement) const {

}

ValidationResult MeasurementValidator::validateMeasurement(
    const MgmtMeasurement& measurement) const {

}
