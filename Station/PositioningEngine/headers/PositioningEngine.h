#ifndef POSITIONING_ENGINE_H
#define POSITIONING_ENGINE_H

#include "Common.h"
#include "Protocol.h"
#include "RssiProcessor.h"
#include "PositionHistory.h"

#include <unordered_map>

struct AnchorConfig {
    uint32_t probe_id{};

    double x{};
    double y{};

    double rssi_at_1m{-40.0};
    double path_loss_exponent{2.5};
};

struct AnchorObservation {
    uint32_t probe_id{};
    int64_t timestamp_us{};
    RssiType rssi{};
    uint8_t channel{};

    std::optional<CsiMeasurement> csi;
};

struct AccessPointObservation {
    Mac bssid{};
    int64_t timestamp_us{};

    std::vector<AnchorObservation> anchors;
};

using AnchorList = std::array<AnchorConfig, 3>;

struct AccessPointState {
    Mac bssid;

    std::array<AnchorState, 3> anchors;
    PositionHistoryManager history;

    AccessPointState(Mac mac, const AnchorList&, RssiFilterConfig, PositionHistoryConfig);
};

struct PositioningConfig {
    Sec window_duration{5};
    MSec update_interval{1000};
    size_t min_samples_per_anchor{3};
    size_t anchor_count{3};

    RssiFilterConfig rssi;
    PositionHistoryConfig history;
};

class PositioningEngine {
public:
    explicit PositioningEngine(PositioningConfig, AnchorList);

    void addMeasurement(uint64_t, const WifiAccessPoint&, Timestamp);

    std::optional<PositionEstimate>
    calculatePosition(const AccessPointState&, Timestamp);

    std::vector<PositionEstimate> updatePositions(Timestamp);

private:
    PositioningConfig m_config;
    AnchorList m_anchors;

    std::unordered_map<std::string, AccessPointState> m_accessPoints;
};

#endif // !POSITIONING_ENGINE_H
