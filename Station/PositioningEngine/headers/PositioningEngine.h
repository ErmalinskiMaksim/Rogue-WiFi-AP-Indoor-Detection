#ifndef POSITIONING_ENGINE_H
#define POSITIONING_ENGINE_H

#include "Protocol.h"
#include "RssiProcessor.h"
#include "PositionHistory.h"

#include <unordered_map>

class PositioningEngine {
    using AnchorID = uint32_t;

    struct AnchorConfig {
        Position pos{};

        double rssi_at_1m{-40.0};
        double path_loss_exponent{2.5};

        AnchorID probe_id{};
    };

    struct AnchorObservation {
        int64_t timestamp_us{};
        AnchorID  probe_id{};
        RssiType rssi{};
    };

    struct AccessPointObservation {
        Mac bssid{};
        std::vector<AnchorObservation> anchors;
        int64_t timestamp_us{};
    };

    struct AnchorState {
        AnchorID probe_id;
        RssiProcessor processor;
    };

    using AnchorList = std::array<AnchorConfig, 3>;

    struct AccessPointState {
        Mac bssid;

        std::array<AnchorState, 3> anchors;
        PositionHistoryManager history;

        AccessPointState(Mac, const AnchorList&, RssiFilterConfig, PositionHistoryManager::Config);
    };

public:
    struct Config {
        Sec window_duration{5};
        MSec update_interval{1000};
        size_t min_samples_per_anchor{3};
        size_t anchor_count{3};

        RssiFilterConfig rssi;
        PositionHistoryManager::Config history;
    };

public:
    explicit PositioningEngine(Config, AnchorList);

    void addMeasurement(AnchorID, const WifiAccessPoint&, Timestamp);

    std::optional<PositionEstimate>
    calculatePosition(const AccessPointState&, Timestamp);

    std::vector<PositionEstimate> updatePositions(Timestamp);

private:
    Config m_config;
    AnchorList m_anchors;

    std::unordered_map<Mac, AccessPointState, MacHash> m_accessPoints;
};

#endif // !POSITIONING_ENGINE_H
