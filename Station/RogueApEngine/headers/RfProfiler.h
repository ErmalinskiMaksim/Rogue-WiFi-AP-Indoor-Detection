#ifndef RF_PROFILER_H
#define RF_PROFILER_H

#include "StatisticsTools.h"
#include "WifiRxDataParser.h"

struct RfProfileSnapshot {

};

struct RfProfilesSnapshot {
    //
};

struct RfProfile {
    ObservationTimes times;

    RunningStatistics rssi;
    RunningStatistics noise_floor;
    RunningStatistics snr;

    FrequencyMap<uint8_t> channel_frequency;
    FrequencyMap<uint8_t> secondary_channel_frequency;

    FrequencyMap<Bandwidth> bandwidth_frequency;
    FrequencyMap<uint8_t> mcs_frequency;
    FrequencyMap<uint8_t> phy_mode_frequency;

    BooleanFrequency smoothing;
    BooleanFrequency not_sounding;
    BooleanFrequency sgi;
    BooleanFrequency fec_coding;

    FrequencyMap<uint8_t> stbc_frequency;
    FrequencyMap<uint8_t> aggregation_frequency;

    RunningStatistics ampdu_count;
};

#endif
