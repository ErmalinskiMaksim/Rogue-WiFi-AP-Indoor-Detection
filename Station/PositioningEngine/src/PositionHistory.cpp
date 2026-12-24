#include "PositionHistory.h"

PositionHistoryManager::PositionHistoryManager(Config cfg)
    : m_config{std::move(cfg)}
{}

/* Removes old position estimates */
void PositionHistoryManager::pruneOldHistory(WallTimestamp now) noexcept {

    if (!m_history.empty()) {
        const auto cutoff = now - m_config.retention;

        while (m_history.front().timestamp < cutoff
                && !m_history.empty()) {
            m_history.pop_front();
        }
    }
}

/* Adds a new position estimate */
bool PositionHistoryManager::addPositionEstimate(
        PositionEstimate estimate, WallTimestamp now) {

    pruneOldHistory(now);

    if (!m_history.empty()) {
        auto elapsed =
            estimate.timestamp - m_history.back().timestamp;

        if (elapsed < m_config.min_interval)
            return false;
    }

    m_history.push_back(std::move(estimate));

    while (m_history.size() > m_config.max_estimates)
        m_history.pop_front();

    return true;
}

/* Returns position estimate history */
const HistoryBuffer& PositionHistoryManager::getHistory() const noexcept {
    return m_history;
}
