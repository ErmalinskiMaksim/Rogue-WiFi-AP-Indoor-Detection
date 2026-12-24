#ifndef CSI_PROFILER_H
#define CSI_PROFILER_H

#include "StatisticsTools.h"

struct CsiProfileSnapshot {

};

struct CsiProfilesSnapshot {

};

struct CsiProfile {
    ObservationTimes times;

    uint64_t measurement_count{};

    RunningStatistics compensation_gain;
    RunningStatistics agc_gain;
    RunningStatistics fft_gain;

    RunningStatistics payload_size;

    uint64_t empty_payload_count{};
};

#endif
