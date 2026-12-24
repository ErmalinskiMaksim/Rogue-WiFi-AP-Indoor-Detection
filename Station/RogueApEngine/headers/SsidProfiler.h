#ifndef SSID_PROFILER_H
#define SSID_PROFILER_H

#include "Protocol.h"
#include "WifiFlagParser.h"
#include "StatisticsTools.h"
#include "IProfiler.h"

#include <unordered_map>
#include <deque>

struct SsidWindowStats {
    TimeWindow window;

    uint64_t observation_count{};

    FrequencyMap<Mac, MacHash> bssid_frequency;

    FrequencyMap<RsnFingerprint, RsnFingerprintHash>
        rsn_frequency;

    FrequencyMap<uint8_t> channel_frequency;

    FrequencyMap<PhyMode> phy_frequency;

    FrequencyMap<AnchorId> probe_frequency;
};

using SsidTumblingStatsManager =
    StatisticsWindowManager<
        SsidWindowStats,
        TumblingWindow>;

using SsidKey = std::string;

struct SsidProfileSnapshot {
    std::string ssid;

    ObservationTimes times;

    FrequencyMap<Mac, MacHash> bssid_frequency;

    std::unordered_map<Mac, ObservationTimes, MacHash>
        bssid_observations;

    FrequencyMap<RsnFingerprint, RsnFingerprintHash>
        rsn_frequency;

    FrequencyMap<uint8_t> channel_frequency;

    FrequencyMap<PhyMode> phy_frequency;

    FrequencyMap<AnchorId> probe_frequency;

    std::deque<SsidWindowStats> window_stats;
};

struct SsidProfilesSnapshot {
    std::unordered_map<SsidKey, SsidProfileSnapshot> profiles;
};

struct SsidProfile {
    std::string ssid;

    ObservationTimes times;

    FrequencyMap<Mac, MacHash> bssid_frequency;

    std::unordered_map<Mac, ObservationTimes, MacHash>
        bssid_observations;

    FrequencyMap<RsnFingerprint, RsnFingerprintHash>
        rsn_frequency;

    FrequencyMap<uint8_t> channel_frequency;

    FrequencyMap<PhyMode> phy_frequency;

    FrequencyMap<AnchorId> probe_frequency;

    std::deque<SsidWindowStats> window_stats;

    SsidTumblingStatsManager windowManager{TumblingWindow{Sec{60}}};

};



// struct StatisticsSnapshot {
//     WallTimestamp created_at;
//
//     std::unordered_map<std::string, SsidProfileSnapshot>
//         ssid_profiles;
// };

class SsidProfiler final : public IProfilerWithSnapshot<SsidProfilesSnapshot> {
    using SsidProfiles =
        std::unordered_map<SsidKey, SsidProfile>;
public:
    
    void process(const MeasurementEnvelope&) override;

    void reset() override;

    SsidProfilesSnapshot makeSnapshot() const override;

private:
    bool isActive(const ObservationTimes&, WallTimestamp, Sec) const;

    void processAp(const MeasurementEnvelope&, const ApObservation&);

    void updateProfile(SsidProfile&, const MeasurementEnvelope&, const ApObservation&);

    void updatePhyFrequency(FrequencyMap<PhyMode>&, uint16_t);

    SsidProfiles m_stats;

    static constexpr size_t MAX_SAVED_WINDOWS = 10;
};

#endif // !SSID_STATISTICS_H
