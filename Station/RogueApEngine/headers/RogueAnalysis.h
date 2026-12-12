#ifndef ROGUE_ANALYSIS_H
#define ROGUE_ANALYSIS_H

#include "UserInventory.h"
#include "StatisticsDatabase.h"
#include <vector>
#include <string>


struct AnalysisInput {
    std::shared_ptr<const ApStatisticsSnapshot> ap;
    std::shared_ptr<const SsidStatisticsSnapshot> ssid;

    std::vector<std::shared_ptr<const ProbeApStatisticsSnapshot>>
        probe_statistics;

    std::shared_ptr<const KnownApSnapshot> known_aps;
};

enum class ThreatType {
    EvilTwin,
    Deauthentication,
    BeaconFlood,
    RfAnomaly
};

enum class Severity {
    Informational,
    Low,
    Medium,
    High,
    Critical
};

struct AnalyzerFinding {
    uint64_t id{};

    std::string analyzer_name;
    ThreatType threat_type;
    Severity severity;

    Mac subject_bssid;

    double confidence{};

    Timestamp detected_at;

    std::vector<uint64_t> evidence_observation_ids;

    std::string description;
};

class IAnalyzer {
public:
    virtual ~IAnalyzer() = default;

    virtual std::string_view name() const = 0;

    virtual std::vector<AnalyzerFinding> analyze(
        const AnalysisInput& input
    ) const = 0;
};

#endif
