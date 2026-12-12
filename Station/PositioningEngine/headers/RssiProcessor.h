#ifndef RSSI_PROCESSOR_H
#define RSSI_PROCESSOR_H

#include "Common.h"
#include <optional>
#include <deque>

using OptRssi = std::optional<double>;

struct RssiSample {
    Timestamp timestamp{};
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

// addSample()
//     |
//     v
// pruneOldSamples()
//     |
//     v
// calculateMedian()
//     |
//     v
// updateEMA()
//     |
//     v
// calculateVariance()
//     |
//     v
// update FilteredRssi


class RssiProcessor {
public:
    explicit RssiProcessor(RssiFilterConfig);

    void pruneOldSamples(Timestamp);
    void addSample(Timestamp, RssiType);
    void reset() noexcept;

    double calculateDistanceWeight(double, double, double) const;
    std::optional<FilteredRssi> filterRssi(size_t) const;

private:
    double calculateVariance(double) const;
    OptRssi calculateMedian(size_t) const;
    void updateEma(double) noexcept;
    void rebuildFilterState();

private:
    RssiFilterConfig m_config;
    // Raw RSSI observations.
    std::deque<RssiSample> m_samples;
    OptRssi m_ema;
    double m_variance{};
};

struct AnchorState {
    uint64_t probe_id;
    RssiProcessor processor;
};

#endif // !RSSI_PROCESSOR_H
