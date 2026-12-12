#include "ApplicationLogic.h"

void analysis_worker(MeasurementQueue& queue, PositioningEngine& positioning)
{
    while (auto item = queue.pop()) {
        std::visit([&](const auto& measurement) {
            using T = std::decay_t<decltype(measurement)>;

            if constexpr (std::is_same_v<T, CsiMeasurement>) {
                // CSI processing will be addressed separately.
            }
            else if constexpr (std::is_same_v<T, WifiSnapshot>) {

                for (const auto& ap : measurement.access_points) {

                    // observations.addObservation(
                    //     item->probe_id,
                    //     ap,
                    //     item->received_at
                    // );

                    positioning.addMeasurement(
                        item->probe_id,
                        ap,
                        item->received_at
                    );
                }
            }

        }, item->measurement);
    }
}
