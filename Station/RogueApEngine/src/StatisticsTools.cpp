#include "StatisticsTools.h"

void ObservationTimes::observe(WallTimestamp timestamp) {
    if (!first_seen || timestamp < *first_seen) {
        first_seen = timestamp;
    }

    if (!last_seen || timestamp > *last_seen) {
        last_seen = timestamp;
    }

    ++observation_count;
}

void BooleanFrequency::add(bool value) {
    if (value) {
        ++true_count;
    } else {
        ++false_count;
    }
}

uint64_t BooleanFrequency::total() const {
    return true_count + false_count;
}

double BooleanFrequency::trueRatio() const {
    const auto count = total();

    return count == 0
        ? 0.0
        : static_cast<double>(true_count) / static_cast<double>(count);
}
