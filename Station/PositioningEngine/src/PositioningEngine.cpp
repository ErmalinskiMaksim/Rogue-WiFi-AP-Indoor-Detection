#include "PositioningEngine.h"
#include "PositionTrilaterator.h"
#include "DistanceEstimator.h"

#include <algorithm>

PositioningEngine::AccessPointState::AccessPointState(
    Mac mac,
    const AnchorList& anchor_configs,
    RssiFilterConfig rssi_config,
    PositionHistoryManager::Config history_config)
    : bssid{mac}
    , anchors{
        AnchorState{anchor_configs[0].probe_id, RssiProcessor{rssi_config}},
        AnchorState{anchor_configs[1].probe_id, RssiProcessor{rssi_config}},
        AnchorState{anchor_configs[2].probe_id, RssiProcessor{rssi_config}}
    }
    , history{std::move(history_config)}
{}

PositioningEngine::PositioningEngine(Config config, AnchorList anchors)
    : m_config(config)
    , m_anchors(std::move(anchors))
{
    auto sz = m_anchors.size();
    if (m_config.anchor_count != sz)
        throw std::invalid_argument("Invalid anchor count");

    for (auto i = 0uz; i < sz; ++i) {
        for (auto j = i + 1; j < sz; ++j) {
            if (m_anchors[i].probe_id == m_anchors[j].probe_id)
                throw std::invalid_argument("Duplicate anchor ID");
        }
    }
}

void PositioningEngine::addMeasurement(
    AnchorID probeID, const WifiAccessPoint& ap, Timestamp receivedAt) {

    auto idComp = [probeID](const auto& anchor) {
            return anchor.probe_id == probeID;
    };

    // Check whether the anchor is registered.
    auto anchor = std::find_if(m_anchors.begin(), m_anchors.end(), idComp);
    if (anchor == m_anchors.end())
        return;

    // Find or create AP record.
    auto [it, inserted] = m_accessPoints.try_emplace(
            ap.bssid
        ,   ap.bssid
        ,   m_anchors
        ,   m_config.rssi
        ,   m_config.history
    );
    auto& apAnchors = it->second.anchors;

    // Initialize AP record only once.
    if (inserted) {
        for (size_t i = 0; i < m_anchors.size(); ++i) {
            apAnchors[i].probe_id = m_anchors[i].probe_id;
        }
    }

    // Find corresponding anchor.
    auto anchor_it = std::find_if(apAnchors.begin(), apAnchors.end(), idComp);
    if (anchor_it == apAnchors.end())
        return;

    // Store measurement.
    anchor_it->processor.addSample(receivedAt, ap.rssi);
    anchor_it->processor.pruneOldSamples(
            receivedAt - m_config.window_duration);
}

std::optional<PositionEstimate>
PositioningEngine::calculatePosition(const AccessPointState& ap, Timestamp now) {
    Trilaterator::AnchorTriplet inputs{};

    for (size_t i = 0; i < m_anchors.size(); ++i) {
        const auto& anchor = m_anchors[i];
        const auto& processor = ap.anchors[i].processor;

        auto rssi = processor.filterRssi(m_config.min_samples_per_anchor);
        if (!rssi)
            return std::nullopt;

        auto distance = PathLossEstimator::estimateDistance({
            rssi->value, anchor.rssi_at_1m, anchor.path_loss_exponent});
        if (!distance)
            return std::nullopt;

        auto weight = processor.calculateDistanceWeight(
            rssi->variance, *distance, anchor.path_loss_exponent);

        inputs[i] = TrilaterationAnchor {
            .pos = anchor.pos,
            .distance = *distance,
            .weight = weight
        };
    }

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

std::vector<PositionEstimate>
PositioningEngine::updatePositions(Timestamp now) {
    std::vector<PositionEstimate> results;

    for (auto& [key, ap] : m_accessPoints) {
        auto estimate = calculatePosition(ap, now);

        if (!estimate)
            continue;

        if (!ap.history.addPositionEstimate(*estimate, now))
            continue;

        results.push_back(std::move(*estimate));
    }

    return results;
}
