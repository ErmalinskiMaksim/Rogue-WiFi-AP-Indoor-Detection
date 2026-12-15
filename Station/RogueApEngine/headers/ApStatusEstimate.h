#ifndef AP_STATUS_ESTIMATE_H
#define AP_STATUS_ESTIMATE_H

#include "Common.h"
#include "CommunicationQueue.h"

using ApStatusID = uint64_t;

enum class ThreatType {
    EvilTwin,
    Deauthentication,
    BeaconFlood,
    RfAnomaly,
    None
};

enum class Severity {
    Safe, 
    Unknown,
    Rogue
};

struct ApStatusEstimate {
    ApStatusID id{};

    ThreatType threat_type;
    Severity severity;

    Mac bssid;
    double confidence{};
    Timestamp detected;
    std::string description;
};

using ApStatusQueue = CommunicationQueue<ApStatusEstimate>;

#endif
