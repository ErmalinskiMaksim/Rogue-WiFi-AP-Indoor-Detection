#ifndef POSITION_ESTIMATE_H
#define POSITION_ESTIMATE_H

#include "Common.h"

struct PositionEstimate {
    Mac bssid{};
    Position pos{};
    double confidence{};
    Timestamp timestamp;
};

#endif // !POSITION_ESTIMATE_H
