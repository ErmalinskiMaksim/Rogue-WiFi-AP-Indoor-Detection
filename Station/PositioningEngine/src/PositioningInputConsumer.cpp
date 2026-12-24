#include "PositioningInputConsumer.h"
#include "AnchorConnectionState.h"
#include "PositioningEngine.h"
#include <stdexcept>

PositioningInputConsumer::PositioningInputConsumer(
        PositioningDataQueueView dq, PositioningAnchorQueueView aq, PositioningEngineView e)
    : r_dataQueue{dq}
    , r_anchorQueue{aq}
    , r_engine{e}
{
    auto* wakeup = r_dataQueue.get().getWakeup();
    if (!wakeup || wakeup != r_anchorQueue.get().getWakeup())
        throw std::invalid_argument("ConsumerWakeup missing or not same");
    
    p_wakeup = wakeup;
}

void PositioningInputConsumer::consume(std::stop_token stop) {
    static constexpr size_t ANCHOR_BUDGET = 3;
    static constexpr size_t DATA_BUDGET = 20;

    while (!stop.stop_requested()) {
        auto generation = p_wakeup->generation();

        bool anchorProcessed = processQueue(
            r_anchorQueue.get(),
            [this](const auto& msg) {
                processAnchor(msg);
            },
            ANCHOR_BUDGET
        );

        bool dataProcessed = processQueue(
            r_dataQueue.get(),
            [this](const auto& msg) {
                processMeasurement(msg);
            },
            DATA_BUDGET
        );

        if (!anchorProcessed && !dataProcessed)
            p_wakeup->wait(generation, stop);
    }
}

void PositioningInputConsumer::processMeasurement(const MeasurementEnvelope& measurement) {
    auto& engine = r_engine.get();

    std::visit([&](const auto& item) {
        using T = std::decay_t<decltype(item)>;

        if constexpr (std::is_same_v<T, WifiSnapshot>) {
            for (const auto& ap : item.access_points)
                engine.addMeasurement(measurement.probe_id, ap, measurement.captured_at_utc);
        } else if constexpr (std::is_same_v<T, CsiMeasurement>
                || std::is_same_v<T, MgmtMeasurement>) {
            engine.addMeasurement(measurement.probe_id, item.ap, measurement.captured_at_utc);
        }
    }, measurement.measurement);
}

void PositioningInputConsumer::processAnchor(AnchorConnectionMessage msg) {
    switch(msg.state) {
        case AnchorConnectionState::Connected:
            r_engine.get().addAnchor({.probe_id = msg.probe_id});
            break;
        case AnchorConnectionState::Disconnected:
            r_engine.get().removeAnchor(msg.probe_id);
            break;
        default:
            break; // TODO
    }
}
