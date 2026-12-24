#ifndef POSITIONING_ENGINE_H
#define POSITIONING_ENGINE_H

#include "PositionEstimate.h"
#include "Protocol.h"
#include "RssiProcessor.h"
#include "PositionHistory.h"

#include <unordered_map>

using ApPositionQueueView = std::reference_wrapper<ApPositionQueue>;

class PositioningEngine {
    struct AnchorConfig {
        Position pos{};

        double rssi_at_1m{-40.0};
        double path_loss_exponent{2.5};

        AnchorId probe_id;
    };

    struct AnchorObservation {
        WallTimestamp timestamp_utc{};
        AnchorId  probe_id{};
        RssiType rssi{};
    };

    struct AccessPointObservation {
        Mac bssid{};
        std::vector<AnchorObservation> anchors;
        WallTimestamp timestamp_utc{};
    };

    struct AnchorState {
        AnchorId probe_id;
        RssiProcessor processor;
    };

    using AnchorMap = std::unordered_map<AnchorId, AnchorConfig>;

    struct AccessPointState {
        Mac bssid;

        std::unordered_map<AnchorId, RssiProcessor> anchors;
        PositionHistoryManager history;

        AccessPointState(Mac, PositionHistoryManager::Config);
    };

public:
    struct Config {
        Sec window_duration{5};
        MSec update_interval{1000};
        size_t min_samples_per_anchor{3};
        size_t min_anchors{3};

        RssiFilterConfig rssi;
        PositionHistoryManager::Config history;
    };

public:
    explicit PositioningEngine(ApPositionQueueView);

    // Anchor operations 
    bool addAnchor(AnchorConfig anchor);
    bool removeAnchor(AnchorId id);
    size_t anchorCount() const noexcept;
    bool ready() const noexcept;

    // Measurement operations
    void addMeasurement(AnchorId, const ApObservation&, WallTimestamp);

    void updatePositions(WallTimestamp);

private:

    std::optional<PositionEstimate>
    calculatePosition(const AccessPointState&, WallTimestamp);

    ApPositionQueueView r_outputQueue;

    Config m_config;
    AnchorMap m_anchors;

    std::unordered_map<Mac, AccessPointState, MacHash> m_accessPoints;
};

#endif // !POSITIONING_ENGINE_H
