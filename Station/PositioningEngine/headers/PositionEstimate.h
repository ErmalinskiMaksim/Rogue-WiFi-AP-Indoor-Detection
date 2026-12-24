#ifndef POSITION_ESTIMATE_H
#define POSITION_ESTIMATE_H

#include "Common.h"
#include "CommunicationQueue.h"

struct PositionEstimate {
    Mac bssid{};
    Position pos{};
    double confidence{};
    WallTimestamp timestamp;
};

using ApPositionQueue = CommunicationQueue<PositionEstimate>;

#endif // !POSITION_ESTIMATE_H
