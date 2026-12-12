#ifndef STATISTICS_DATABASE_H
#define STATISTICS_DATABASE_H

#include "RsnParser.h"
#include "Common.h"

struct RssiStatistics {
    uint64_t sample_count{};

    double mean{};
    double variance{};

    RssiType min{};
    RssiType max{};
};

struct ApStatistics {
    Mac bssid{};

    uint64_t observation_count{};

    uint64_t beacon_observations{};
    uint64_t deauth_observations{};
    uint64_t deassoc_observations{};

    Timestamp first_seen;
    Timestamp last_seen;

    std::unordered_set<std::string> observed_ssids;
    RsnFingerprintSet observed_security;

    // BeaconIntervalStatistics beacon_intervals;
};

struct SsidStatistics {
    std::string ssid;

    uint64_t observation_count{};
    uint64_t bssid_count{};
    MacSet observed_bssids;

    Timestamp first_seen;
    Timestamp last_seen;

    RsnFingerprintSet  observed_security;
};

struct ProbeApStatistics {
    uint64_t probe_id;
    Mac bssid;

    uint64_t observation_count{};

    Timestamp first_seen;
    Timestamp last_seen;

    RssiStatistics rssi;

    // ChannelStatistics channels;

    // CsiStatistics csi;
};

/* Snapshots used by further layers */
struct ApStatisticsSnapshot {
    ApStatistics statistics;
};

struct SsidStatisticsSnapshot {
    SsidStatistics statistics;
};

struct ProbeApStatisticsSnapshot {
    ProbeApStatistics statistics;
};

struct WindowStatistics {
    uint64_t observation_count{};

    uint64_t beacon_observations{};
    uint64_t deauth_observations{};
    uint64_t deassoc_observations{};

    Timestamp window_start;
    Timestamp window_end;
};

#endif // !STATISTICS_DATABASE_H
