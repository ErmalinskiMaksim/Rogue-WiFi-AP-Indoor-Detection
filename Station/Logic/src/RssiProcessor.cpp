#include "RssiProcessor.h"
#include "DistanceEstimator.h"
#include <cmath>

// addSample() -> pruneOldSamples() -> calculateMedian() -> updateEMA() -> calculateVariance() -> rebuildFilterState() 
RssiProcessor::RssiProcessor(RssiFilterConfig cfg)
    : m_config{std::move(cfg)}
    , m_samples{}
    , m_ema{}
    , m_variance{}
{
    if (m_config.median_window_size == 0)
        throw std::invalid_argument("Invalid median window size");

    if (!std::isfinite(m_config.ema_alpha) ||
        m_config.ema_alpha <= 0.0 ||
        m_config.ema_alpha > 1.0)
    {
        throw std::invalid_argument("Invalid EMA alpha");
    }

    if (!std::isfinite(m_config.minimum_variance) ||
        !std::isfinite(m_config.maximum_variance) ||
        m_config.minimum_variance <= 0.0 ||
        m_config.maximum_variance < m_config.minimum_variance)
    {
        throw std::invalid_argument("Invalid RSSI variance limits");
    }
}

void RssiProcessor::updateEma(double median) noexcept {
    if (!m_ema) {
        m_ema = median;
        return;
    }

    *m_ema = m_config.ema_alpha 
        * median + (1.0 - m_config.ema_alpha) * *m_ema;
}

void RssiProcessor::rebuildFilterState() {
    m_ema.reset();

    for (size_t i = 1; i <= m_samples.size(); ++i) {
        if (auto median = calculateMedian(i))
            updateEma(*median);
    }

    if (auto median = calculateMedian(m_samples.size()))
        m_variance = calculateVariance(*median);
}

void RssiProcessor::pruneOldSamples(WallTimestamp cutoff) {
    bool anyRemoved = false;

    while (m_samples.front().timestamp < cutoff
            && !m_samples.empty()) {
        m_samples.pop_front();
        anyRemoved = true;
    }

    if (anyRemoved)
        rebuildFilterState();
}

void RssiProcessor::addSample(WallTimestamp now, RssiType rssi) {
    m_samples.push_back({ .timestamp = now, .rssi = rssi });

    if (auto median = calculateMedian(m_samples.size())) {
        updateEma(*median);
        m_variance = calculateVariance(*median);
    }
}

void RssiProcessor::reset() noexcept {
    m_samples.clear();
    m_ema.reset();
    m_variance = 0.0;
}

double RssiProcessor::calculateVariance(double median) const noexcept {
    auto sz = m_samples.size();
    double variance = 0.0;

    auto count = std::min(m_config.median_window_size, sz);
    if (!count)
        return variance;

    for (auto i = sz - count; i < sz; ++i) {
        const double difference = m_samples[i].rssi - median;
        variance += difference * difference;
    }

    return variance / static_cast<double>(count);
}

std::optional<double> RssiProcessor::calculateMedian(size_t end) const {
    auto count = std::min(m_config.median_window_size, end);
    if (!count)
        return std::nullopt;

    std::vector<double> values;
    values.reserve(count);

    for (auto i = end - count; i < end; ++i)
        values.push_back(m_samples[i].rssi);

    auto middle = values.begin() + count / 2;

    std::nth_element(values.begin(), middle, values.end());

    auto upper = *middle;

    if (count % 2)
        return upper;

    auto lower = std::max_element(values.begin(), middle);

    return (*lower + upper) / 2.0;
}

double RssiProcessor::calculateDistanceWeight(
    double rssi_variance, double distance, double path_loss_exponent) const {
    auto variance = std::clamp(
            rssi_variance
            , m_config.minimum_variance
            , m_config.maximum_variance);

    auto derivative = 
        PathLossEstimator::calculateDistanceDerivative(distance, path_loss_exponent);

    auto distance_variance = derivative * derivative * variance;

    return 1.0 / distance_variance;
}

std::optional<FilteredRssi> RssiProcessor::filterRssi(size_t minSamples) const noexcept {
    if (!m_ema || m_samples.size() < minSamples)
        return std::nullopt;

    return FilteredRssi{
        .value = *m_ema,
        .variance = m_variance,
        .sample_count = m_samples.size()
    };
}
