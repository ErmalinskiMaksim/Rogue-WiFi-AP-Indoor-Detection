#include "PositionHistory.h"

PositionHistoryManager::PositionHistoryManager(
    PositionHistoryConfig cfg)
    : m_config{std::move(cfg)}
{}

void PositionHistoryManager::pruneOldHistory(Timestamp now) noexcept {

    if (!m_history.empty()) {
        const auto cutoff = now - m_config.retention;

        while (!m_history.empty() &&
               m_history.front().timestamp < cutoff)
        {
            m_history.pop_front();
        }
    }
}

bool PositionHistoryManager::addPositionEstimate(
        PositionEstimate estimate, Timestamp now) {

    pruneOldHistory(now);

    if (!m_history.empty()) {
        const auto elapsed =
            estimate.timestamp - m_history.back().timestamp;

        if (elapsed < m_config.min_interval)
            return false;
    }

    m_history.push_back(std::move(estimate));

    while (m_history.size() > m_config.max_estimates)
        m_history.pop_front();

    return true;
}

const HistoryBuffer& PositionHistoryManager::getHistory() const noexcept {
    return m_history;
}
