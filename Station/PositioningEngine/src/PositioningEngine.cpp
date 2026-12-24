#include "PositioningEngine.h"
#include "PositionTrilaterator.h"
#include "DistanceEstimator.h"


PositioningEngine::AccessPointState::AccessPointState(Mac mac, PositionHistoryManager::Config history_config)
    : bssid{mac}
    , history{std::move(history_config)}
{}

PositioningEngine::PositioningEngine(ApPositionQueueView output)
    : r_outputQueue(output)
    , m_config(Config{})
{}

bool PositioningEngine::addAnchor(AnchorConfig anchor) {
    return m_anchors.emplace(anchor.probe_id, std::move(anchor)).second;
}

bool PositioningEngine::removeAnchor(AnchorId id) {
    return m_anchors.erase(id) != 0;
}

bool PositioningEngine::ready() const noexcept {
    return m_anchors.size() >= m_config.min_anchors;
}

size_t PositioningEngine::anchorCount() const noexcept {
    return m_anchors.size();
}

void PositioningEngine::addMeasurement(AnchorId probeID, const ApObservation& ap, WallTimestamp receivedAt) {
    auto anchor = m_anchors.find(probeID);

    if (anchor == m_anchors.end())
        return;

    auto [it, inserted] = m_accessPoints.try_emplace(
        ap.bssid,
        ap.bssid,
        m_config.history
    );

    auto& apState = it->second;

    auto [processor, _] = apState.anchors.try_emplace(
        probeID,
        m_config.rssi
    );

    processor->second.addSample(receivedAt, ap.rx.rssi);

    processor->second.pruneOldSamples(
        receivedAt - m_config.window_duration
    );
}

std::optional<PositionEstimate>
PositioningEngine::calculatePosition(
    const AccessPointState& ap,
    WallTimestamp now
) {
    if (!ready())
        return std::nullopt;

    Trilaterator::AnchorTriplet inputs{};

    size_t index = 0;

    // TODO: improve selection
    for (const auto& [id, anchor] : m_anchors) {
        if (index >= inputs.size())
            break;

        auto processor = ap.anchors.find(id);

        if (processor == ap.anchors.end())
            return std::nullopt;

        auto rssi = processor->second.filterRssi(
            m_config.min_samples_per_anchor
        );

        if (!rssi)
            return std::nullopt;

        auto distance = PathLossEstimator::estimateDistance({
            rssi->value,
            anchor.rssi_at_1m,
            anchor.path_loss_exponent
        });

        if (!distance)
            return std::nullopt;

        auto weight = processor->second.calculateDistanceWeight(
            rssi->variance,
            *distance,
            anchor.path_loss_exponent
        );

        inputs[index++] = TrilaterationAnchor{
            .pos = anchor.pos,
            .distance = *distance,
            .weight = weight
        };
    }

    if (index != inputs.size())
        return std::nullopt;

    auto result = Trilaterator::calculate(inputs);

    if (!result || !result->valid)
        return std::nullopt;

    return PositionEstimate{
        .bssid = ap.bssid,
        .pos = result->pos,
        .confidence = result->confidence,
        .timestamp = now
    };
}

void PositioningEngine::updatePositions(WallTimestamp now) {
    auto& output = r_outputQueue.get();

    for (auto& [key, ap] : m_accessPoints) {
        auto estimate = calculatePosition(ap, now);

        if (!estimate)
            continue;

        if (!ap.history.addPositionEstimate(*estimate, now))
            continue;

        output.push(std::move(*estimate));
    }
}
