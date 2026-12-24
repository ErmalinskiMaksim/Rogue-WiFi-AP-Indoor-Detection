#ifndef STATISTIC_SNAPSHOT_H
#define STATISTIC_SNAPSHOT_H

#include "SsidProfiler.h"
#include "BssidProfiler.h"
#include "RsnProfiler.h"
#include "RfProfiler.h"
#include "CsiProfiler.h"

struct StatisticsSnapshot {
    uint64_t generation; // TODO: remove
    WallTimestamp created_at;

    SsidProfilesSnapshot ssid_profile;
    BssidProfilesSnapshot bssid_profile;
    RfProfilesSnapshot rf_profile;
    RsnProfilesSnapshot rsn_profile;
    CsiProfilesSnapshot csi_profile;
};

using StatisticsSnapshotPtr =
    std::shared_ptr<const StatisticsSnapshot>;



#endif
