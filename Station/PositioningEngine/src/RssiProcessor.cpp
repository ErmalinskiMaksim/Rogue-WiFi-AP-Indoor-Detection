#include "RssiProcessor.h"
#include <cmath>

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

// called after inserting a new element and calculating median
void RssiProcessor::updateEma(double median) noexcept
{
    const double alpha = m_config.ema_alpha;

    if (!m_ema) {
        m_ema = median;
        return;
    }

    *m_ema = alpha * median + (1.0 - alpha) * *m_ema;
}

void RssiProcessor::rebuildFilterState()
{
    m_ema.reset();
    m_variance = 0.0;

    for (size_t i = 1; i <= m_samples.size(); ++i) {
        if (auto median = calculateMedian(i))
            updateEma(*median);
    }

    if (auto median = calculateMedian(m_samples.size()))
        m_variance = calculateVariance(*median);
}

void RssiProcessor::pruneOldSamples(Timestamp cutoff)
{
    bool removed = false;

    while (!m_samples.empty() &&
           m_samples.front().timestamp < cutoff)
    {
        m_samples.pop_front();
        removed = true;
    }

    if (removed)
        rebuildFilterState();
}

void RssiProcessor::addSample(Timestamp now, RssiType rssi)
{
    m_samples.push_back({ .timestamp = now, .rssi = rssi });

    if (auto median = calculateMedian(m_samples.size()); median) {
        updateEma(*median);
        m_variance = calculateVariance(*median);
    }
}

void RssiProcessor::reset() noexcept {
    m_samples.clear();
    m_ema.reset();
    m_variance = 0.0;
}

double RssiProcessor::calculateVariance(double median) const {
    auto sz = m_samples.size();
    double variance = 0.0;

    const size_t count = std::min(
        m_config.median_window_size,
        m_samples.size());

    if (!count)
        return variance;

    for (size_t i = sz - count; i < sz; ++i) {
        const double difference = m_samples[i].rssi - median;
        variance += difference * difference;
    }

    return variance / static_cast<double>(count);
}

OptRssi RssiProcessor::calculateMedian(size_t end) const
{
    const size_t count = std::min(
        m_config.median_window_size,
        end);

    if (count == 0)
        return std::nullopt;

    std::vector<double> values;
    values.reserve(count);

    for (size_t i = end - count; i < end; ++i)
        values.push_back(m_samples[i].rssi);

    const auto middle = values.begin() + count / 2;

    std::nth_element(
        values.begin(),
        middle,
        values.end());

    const double upper = *middle;

    if (count % 2 != 0)
        return upper;

    const auto lower = std::max_element(
        values.begin(),
        middle);

    return (*lower + upper) / 2.0;
}

double RssiProcessor::calculateDistanceWeight(
    double rssi_variance, double distance, double path_loss_exponent) const
{
    const double variance = std::clamp(
        rssi_variance,
        m_config.minimum_variance,
        m_config.maximum_variance);

    const double derivative =
        std::log(10.0) * distance /
        (10.0 * path_loss_exponent);

    const double distance_variance =
        derivative * derivative * variance;

    return 1.0 / distance_variance;
}

std::optional<FilteredRssi> RssiProcessor::filterRssi(size_t minSamples) const {
    if (!m_ema || m_samples.size() < minSamples)
        return std::nullopt;

    return FilteredRssi{
        .value = *m_ema,
        .variance = m_variance,
        .sample_count = m_samples.size()
    };
}


// REBUILD FILTER STATE AFTER PRUNING
