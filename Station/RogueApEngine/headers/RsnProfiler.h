#ifndef RSN_PROFILER_H
#define RSN_PROFILER_H

#include "RsnParser.h"
#include "StatisticsTools.h"

#include <map>

using RsnProfileId = uint64_t;
// struct RsnProfileDistribution {
//     RsnFingerprint profile;
//
//     MacSet bssids;
// };

struct RsnConsistency {
    uint32_t distinct_profiles{};
    uint32_t participating_bssids{};

    float dominant_profile_ratio{};
    float consistency_ratio{};
};

struct RsnProfileSnapshot {

};

struct RsnProfilesSnapshot {
    std::unordered_map<RsnFingerprint, RsnProfileSnapshot, RsnFingerprintHash>
        profiles;
};

struct RsnProfile {
    RsnProfileId id;
    RsnFingerprint fingerprint;

    ObservationTimes times;

    uint64_t observation_count{};

    MacSet bssids;
    std::unordered_set<std::string> ssids;
    std::unordered_set<AnchorId> probes;
};

struct RsnTransition {
    RsnFingerprint from;
    RsnFingerprint to;

    uint64_t occurrence_count{};

    ObservationTimes times;
};

struct RsnStatistics {
    std::map<RsnFingerprint, RsnProfile> profiles;

    std::map<
        std::pair<RsnFingerprint, RsnFingerprint>,
        RsnTransition
    > transitions;
};
#endif
