#ifndef ANCHOR_RF_PROFILER_H
#define ANCHOR_RF_PROFILER_H

#include "StatisticsTools.h"



struct RfProfile {
    ObservationTimes times;

    RunningStatistics rssi;
    RunningStatistics noise_floor;
    RunningStatistics snr;

    std::unordered_map<uint8_t, uint64_t>
        channel_distribution;

    std::unordered_map<uint8_t, uint64_t>
        secondary_channel_distribution;

    std::unordered_map<uint8_t, uint64_t>
        bandwidth_distribution;

    std::unordered_map<uint8_t, uint64_t>
        mcs_distribution;

    std::unordered_map<uint8_t, uint64_t>
        sig_mode_distribution;

    uint64_t extended_rx_count{};
};

#endif
