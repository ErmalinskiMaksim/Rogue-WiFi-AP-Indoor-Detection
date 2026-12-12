#ifndef POSITION_HISTORY_H
#define POSITION_HISTORY_H

#include "Common.h"

#include <deque>

struct PositionEstimate {
    Mac bssid{};
    double x{};
    double y{};
    double confidence{};
    Timestamp timestamp;
};

struct PositionHistoryConfig {
    Sec retention{3600};
    size_t max_estimates{120};
    MSec min_interval{1000};
};

using HistoryBuffer = std::deque<PositionEstimate>;

class PositionHistoryManager {
public:
    explicit PositionHistoryManager(PositionHistoryConfig);

    bool addPositionEstimate(PositionEstimate, Timestamp);
    const HistoryBuffer& getHistory() const noexcept;
private:
    void pruneOldHistory(Timestamp) noexcept;
private:
    PositionHistoryConfig m_config;
    HistoryBuffer m_history;
};

#endif // !POSITION_HISTORY_H
