#ifndef DISTANCE_ESTIMATOR_H
#define DISTANCE_ESTIMATOR_H

#include <cmath>
#include <optional>

// ---------------------------------------------
// PATH LOSS ESTIMATOR 
// ---------------------------------------------

struct PathLossParams {
    double rssi;
    double rssi_at_1m;
    double path_loss_exponent;
};

/* Path Loss model distance calculator. */
class PathLossEstimator {
public:
    static std::optional<double>
    estimateDistance(const PathLossParams& params) noexcept {
        if (!validInput(params))
            return std::nullopt;

        auto distance = std::pow(10.0
            , (params.rssi_at_1m - params.rssi)
                / (10.0 * params.path_loss_exponent));

        if (!std::isfinite(distance) || distance <= 0.0)
            return std::nullopt;

        return distance;
    }

    static double calculateDistanceDerivative(
            double distance, double path_loss_exponent) noexcept {
        return std::log(10.0) * distance / (10.0 * path_loss_exponent);
    }

private:
    static bool validInput(const PathLossParams& params) {
        return  std::isfinite(params.rssi)
            &&  std::isfinite(params.rssi_at_1m)
            &&  std::isfinite(params.path_loss_exponent)
            && params.path_loss_exponent > 0.0;
    }
};

#endif // !DISTANCE_ESTIMATOR_H
