#ifndef POSITION_HISTORY_H
#define POSITION_HISTORY_H

#include "PositionEstimate.h"

#include <deque>

using HistoryBuffer = std::deque<PositionEstimate>;

/* Manages position estimate history recorded by an anchor. */
class PositionHistoryManager {
public:
    struct Config {
        Sec retention{3600};
        size_t max_estimates{120};
        MSec min_interval{1000};
    };

public:
    explicit PositionHistoryManager(Config);

    bool addPositionEstimate(PositionEstimate, WallTimestamp);
    const HistoryBuffer& getHistory() const noexcept;
private:
    void pruneOldHistory(WallTimestamp) noexcept;
private:
    Config m_config;
    HistoryBuffer m_history;
};

#endif // !POSITION_HISTORY_H
