#include "PositioningEngine.h"
#include "RssiProcessor.h"
#include "Trilaterator.h"
#include "DistanceEstimator.h"

#include <algorithm>

AccessPointState::AccessPointState(
    Mac mac,
    const AnchorList& anchor_configs,
    RssiFilterConfig rssi_config,
    PositionHistoryConfig history_config)
    : bssid{mac}
    , anchors{
        AnchorState{anchor_configs[0].probe_id, RssiProcessor{rssi_config}},
        AnchorState{anchor_configs[1].probe_id, RssiProcessor{rssi_config}},
        AnchorState{anchor_configs[2].probe_id, RssiProcessor{rssi_config}}
    }
    , history{std::move(history_config)}
{}

PositioningEngine::PositioningEngine(
        PositioningConfig config, AnchorList anchors)
    : m_config(config)
    , m_anchors(std::move(anchors))
{
    if (m_config.anchor_count != m_anchors.size())
        throw std::invalid_argument("Invalid anchor count");

    for (size_t i = 0; i < m_anchors.size(); ++i) {
        for (size_t j = i + 1; j < m_anchors.size(); ++j) {
            if (m_anchors[i].probe_id == m_anchors[j].probe_id)
                throw std::invalid_argument("Duplicate anchor ID");
        }
    }
}

void PositioningEngine::addMeasurement(
    uint64_t probeID, const WifiAccessPoint& ap, Timestamp receivedAt)
{
    // Check whether the anchor is registered.
    const auto anchor_it = std::find_if(
        m_anchors.begin(),
        m_anchors.end(),
        [probeID](const AnchorConfig& anchor) {
            return anchor.probe_id == probeID;
        });

    if (anchor_it == m_anchors.end())
        return;

    // Find or create AP record.
    auto [it, inserted] = m_accessPoints.try_emplace(
        toBssidString(ap.bssid)
        , ap.bssid
        ,   m_anchors
        ,   m_config.rssi
        ,   m_config.history
    );

    auto& window = it->second;

    // Initialize AP record only once.
    if (inserted) {
        for (size_t i = 0; i < m_anchors.size(); ++i) {
            window.anchors[i].probe_id =
                m_anchors[i].probe_id;
        }
    }

    // Find corresponding anchor window.
    auto anchor_window_it = std::find_if(
        window.anchors.begin(),
        window.anchors.end(),
        [probeID](const AnchorState& anchor) {
            return anchor.probe_id == probeID;
        });

    if (anchor_window_it == window.anchors.end())
        return;

    // Store measurement.
    anchor_window_it->processor.addSample(receivedAt, ap.rssi);

    anchor_window_it->processor.pruneOldSamples(
            receivedAt - m_config.window_duration);
}

std::optional<PositionEstimate>
PositioningEngine::calculatePosition(const AccessPointState& window, Timestamp now)
{
    std::array<TrilaterationAnchor, 3> inputs{};

    for (size_t i = 0; i < m_anchors.size(); ++i) {
        const auto& anchor = m_anchors[i];
        const auto& observations = window.anchors[i];

        auto rssi = observations.processor.filterRssi(m_config.min_samples_per_anchor);

        if (!rssi)
            return std::nullopt;

        auto distance = PathLossEstimator::estimateDistance({
            (*rssi).value, anchor.rssi_at_1m, anchor.path_loss_exponent});

        if (!distance)
            return std::nullopt;

        const double weight =
            observations.processor.calculateDistanceWeight(
                rssi->variance, *distance, anchor.path_loss_exponent);

        inputs[i] = TrilaterationAnchor {
            .x = anchor.x,
            .y = anchor.y,
            .distance = *distance,
            .weight = weight
        };
    }

    auto result = Trilaterator::calculate(inputs);

    if (!result || !result->valid)
        return std::nullopt;

    return PositionEstimate{
        .bssid = window.bssid,
        .x = result->x,
        .y = result->y,
        .confidence = result->confidence,
        .timestamp = now
    };
}

std::vector<PositionEstimate>
PositioningEngine::updatePositions(Timestamp now)
{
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
