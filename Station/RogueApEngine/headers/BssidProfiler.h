#ifndef BSSID_PROFILER_H
#define BSSID_PROFILER_H

#include "Common.h"
#include "RsnParser.h"
#include "StatisticsTools.h"
#include <unordered_map>

struct RsnChange {
    bool akm_weakened{};
    bool pairwise_weakened{};
    bool group_cipher_weakened{};

    bool pmf_requirement_removed{};
    bool pmf_capability_removed{};

    bool management_protection_weakened{};

    bool profile_changed{};
};

struct BssidCapabilityStats {
};

struct BssidProfileSnapshot {
};

struct BssidProfilesSnapshot {
    std::unordered_map<Mac, BssidProfileSnapshot, MacHash> profiles;
};

struct BssidStatistics {
    ObservationTimes times;
    Mac bssid {};

    struct Identity {
        std::unordered_set<std::string> ssids;
        FrequencyMap<std::string> ssid_distribution;
        RsnFingerprintSet rsn_profiles;
        std::unordered_set<AnchorId> probes;
    } identity;

    struct Security {
        uint64_t observations{};
        uint64_t security_change_frequency{};
        FrequencyMap<RsnFingerprint, RsnFingerprintHash> profile_distribution;
        RsnFingerprint current;

        WallTimestamp last_seen;
    } security;

    struct Capability {
        uint16_t observed_flags_union{};

        uint16_t observed_flags_intersection{};

        std::unordered_map<uint16_t, uint64_t>
            flag_combinations;

        uint64_t capability_change_count{};

    } capabilities;

    struct Management {
        ObservationTimes times;
        uint64_t total_frames{};

        FrequencyMap<uint8_t> type_frequency;
        FrequencyMap<uint16_t> reason_code_frequency;
        FrequencyMap<uint16_t> beacon_interval_frequency;
        FrequencyMap<uint16_t> sequence_number_frequency;

        uint64_t duplicate_sequence_count{};
        
        RunningStatistics sequence_gap;
        
        RunningStatistics beacon_interval;
    } management;
    struct Radio {
    //     uint64_t observation_count{};
    //     RunningStatistics rssi;
    //     RunningStatistics noise_floor;
        std::unordered_map<uint8_t, uint64_t> channel_counts;
    //     std::unordered_map<uint8_t, uint64_t> mcs_counts;
    } radio;
};

// Also, sequence number alone is not sufficient to establish a duplicate frame. Retransmissions can reuse sequence numbers, and different frame contexts can have the same sequence number.
//
// For a more meaningful duplicate metric, use a key incorporating at least:
//
// Transmitter address.
//
// Sequence number.
//
// Fragment number, if available.
//
// Frame type/subtype, if available.

struct BssidProfile {
    Mac bssid{};

    ObservationTimes times;

    // Identity
    std::unordered_set<std::string> observed_ssids;

    // Capabilities
    uint16_t observed_flags{};

    // Security
    // std::unordered_set<RsnFingerprint, RsnFingerprintHash> rsn_fingerprints;
    std::unordered_map<RsnFingerprint, uint64_t, RsnFingerprintHash>
        profile_counts;

    // Radio
    std::unordered_map<uint32_t, uint64_t>
        probe_observations;

    std::unordered_map<uint8_t, uint64_t>
        channel_distribution;

    // Management
    uint64_t beacon_count{};
    uint64_t management_frame_count{};

    MacSet observed_transmitters;
    MacSet observed_receivers;
};

#endif
