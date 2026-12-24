#ifndef RSSI_PROCESSOR_H
#define RSSI_PROCESSOR_H

#include "Common.h"
#include <optional>
#include <deque>

struct RssiSample {
    WallTimestamp timestamp{};
    RssiType rssi{};
};

struct FilteredRssi {
    double value{};
    double variance{};
    size_t sample_count{};
};

struct RssiFilterConfig {
    size_t median_window_size{5};

    double ema_alpha{0.25};

    double minimum_variance{1.0};
    double maximum_variance{100.0};
};

/* RSSI processor. Accumulates and filters RSSI over a time window
 * to produce a single smoothened result. */
class RssiProcessor {
public:
    explicit RssiProcessor(RssiFilterConfig);

    void pruneOldSamples(WallTimestamp);
    void addSample(WallTimestamp, RssiType);
    void reset() noexcept;

    double calculateDistanceWeight(double, double, double) const;
    std::optional<FilteredRssi> filterRssi(size_t) const noexcept;

private:
    double calculateVariance(double) const noexcept;
    std::optional<double> calculateMedian(size_t) const;
    void updateEma(double) noexcept;
    void rebuildFilterState();

private:
    RssiFilterConfig m_config;
    // Raw RSSI observations.
    std::deque<RssiSample> m_samples;
    std::optional<double> m_ema;
    double m_variance{};
};

#endif // !RSSI_PROCESSOR_H
