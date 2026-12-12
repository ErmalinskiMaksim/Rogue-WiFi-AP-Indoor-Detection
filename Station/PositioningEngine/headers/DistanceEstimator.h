#ifndef DISTANCE_ESTIMATOR_H
#define DISTANCE_ESTIMATOR_H

#include <concepts>
#include <cmath>
#include <optional>

template<typename Estimator, typename Params>
concept DistanceEstimator = requires(Params p) {
    { Estimator::estimateDistance(p) } -> std::same_as<double>;
};

// ---------------------------------------------
// PATH LOSS ESTIMATOR 
// ---------------------------------------------

struct PathLossParams {
    double rssi;
    double rssi_at_1m;
    double path_loss_exponent;
};

class PathLossEstimator {
public:
    static std::optional<double> estimateDistance(
        const PathLossParams& params) noexcept
    {
        if (!std::isfinite(params.rssi) ||
            !std::isfinite(params.rssi_at_1m) ||
            !std::isfinite(params.path_loss_exponent) ||
            params.path_loss_exponent <= 0.0)
        {
            return std::nullopt;
        }

        const double distance = std::pow(
            10.0,
            (params.rssi_at_1m - params.rssi) /
            (10.0 * params.path_loss_exponent));

        if (!std::isfinite(distance) || distance <= 0.0)
            return std::nullopt;

        return distance;
    }
};

#endif // !DISTANCE_ESTIMATOR_H
