#ifndef STATISTICS_TOOLS_H
#define STATISTICS_TOOLS_H

#include "Common.h"
#include <cmath>
#include <cstdint>
#include <type_traits>
#include <unordered_map>
#include <concepts>

struct ObservationTimes {
    std::optional<WallTimestamp> first_seen;
    std::optional<WallTimestamp> last_seen;

    uint64_t observation_count{};

    void observe(WallTimestamp);
};

// [start; end)
struct TimeWindow {
    WallTimestamp start;
    WallTimestamp end;
};

class IWindowPolicy {
public:
    virtual ~IWindowPolicy() = default;

    virtual void reset(WallTimestamp now) = 0;

    virtual bool shouldClose(WallTimestamp now) const = 0;

    virtual TimeWindow currentWindow() const = 0;

    virtual void advance(WallTimestamp now) = 0;
};

class TumblingWindow final : public IWindowPolicy {
public:
    explicit TumblingWindow(Sec duration)
        : m_duration(duration) {}

    void reset(WallTimestamp now) override {
        m_start = now;
    }

    bool shouldClose(WallTimestamp now) const override {
        return now >= m_start + m_duration;
    }

    TimeWindow currentWindow() const override {
        return {
            .start = m_start,
            .end = m_start + m_duration
        };
    }

    void advance(WallTimestamp now) override {
        // Skip empty windows.
        const auto elapsed = now - m_start;
        const auto periods = elapsed / m_duration;

        m_start += periods * m_duration;
    }

private:
    Sec m_duration;
    WallTimestamp m_start;
};

class RollingWindow final : public IWindowPolicy {
public:
    RollingWindow(Sec duration, Sec interval)
        : m_duration(duration),
          m_interval(interval) {}

    void reset(WallTimestamp now) override {
        m_start = now;
    }

    bool shouldClose(WallTimestamp now) const override {
        return now >= m_start + m_interval;
    }

    TimeWindow currentWindow() const override {
        return {
            .start = m_start,
            .end = m_start + m_duration
        };
    }

    void advance(WallTimestamp now) override {
        // Skip empty windows.
        const auto elapsed = now - m_start;
        const auto periods = elapsed / m_interval;

        m_start += periods * m_interval;
    }
private:
    Sec m_duration;
    Sec m_interval;

    WallTimestamp m_start;
};

template<typename Stats>
concept WindowStats = requires(Stats s) {
    { s.window } -> std::convertible_to<TimeWindow>;
};

template<typename Policy>
concept WindowPolicy = std::is_base_of_v<IWindowPolicy, Policy>;

template<WindowStats Stats, WindowPolicy Policy>
class StatisticsWindowManager {
public:
    explicit StatisticsWindowManager(Policy policy)
        : m_policy(std::move(policy)) {}

    template<typename UpdateFn>
    void observe(WallTimestamp timestamp, UpdateFn&& update) {
        if (!m_initialized) {
            m_policy.reset(timestamp);
            m_stats.window = m_policy.currentWindow();
            m_initialized = true;
        }

        if (m_policy.shouldClose(timestamp)) {
            finalize(timestamp);
        }

        update(m_stats);
        ++m_stats.observation_count;
    }

    std::optional<Stats> takeCompleted() {
        auto result = std::move(m_completed);
        m_completed.reset();
        return result;
    }

private:
    void finalize(WallTimestamp now) {
        m_completed = std::move(m_stats);

        m_policy.advance(now);

        m_stats = Stats{};
        m_stats.window = m_policy.currentWindow();
    }

    Policy m_policy;
    Stats m_stats{};

    std::optional<Stats> m_completed;
    bool m_initialized{};
};

template<typename T, typename Hash = std::hash<T>>
using FrequencyMap = std::unordered_map<T, uint64_t, Hash>;

template<typename T, typename Hash = std::hash<T>>
class FrequencyCounter {
public:
    void add(const T& value) {
        ++m_counts[value];
    }

    [[nodiscard]]
    uint64_t count(const T& value) const {
        auto it = m_counts.find(value);
        return it == m_counts.end() ? 0 : it->second;
    }

private:
    FrequencyMap<T, Hash> m_counts;
};


struct BooleanFrequency {
    uint64_t true_count{};
    uint64_t false_count{};

    void add(bool);
    uint64_t total() const;
    double trueRatio() const;
};

// Welford's online algorithm
class RunningStatistics {
public:
    void add(double value) {
        if (m_count == 0) {
            m_min = m_max = value;
        } else {
            m_min = std::min(m_min, value);
            m_max = std::max(m_max, value);
        }

        ++m_count;

        const double delta = value - m_mean;
        m_mean += delta / static_cast<double>(m_count);
        const double delta2 = value - m_mean;

        m_m2 += delta * delta2;
    }

    [[nodiscard]]
    double variance() const {
        return m_count > 1 ? m_m2 / static_cast<double>(m_count - 1) : 0.0;
    }

    [[nodiscard]]
    double standard_deviation() const {
        return std::sqrt(variance());
    }

    double min() const noexcept {
        return m_min;
    }

    double max() const noexcept {
        return m_max;
    }

    double mean() const noexcept {
        return m_mean;
    }

    uint64_t count() const noexcept {
        return m_count;
    }
private:
    uint64_t m_count{};

    double m_min{};
    double m_max{};

    double m_mean{};
    double m_m2{};
};

#endif
