#include "ProfilerManager.h"

StatisticsSnapshot ProfilerManager::process(const MeasurementEnvelope& envelope) {
    for (auto& profiler : m_profilers) {
        profiler.profiler->process(envelope);
    }

    return createSnapshot();
}

void ProfilerManager::reset() {
    for (auto& profiler : m_profilers) {
        profiler.profiler->reset();
    }
}

StatisticsSnapshot ProfilerManager::createSnapshot() {
    StatisticsSnapshot snapshot{};

    snapshot.generation = ++m_generation;
    snapshot.created_at = SystemClock::now();

    for (auto& entry : m_profilers) {
        entry.capture(*entry.profiler, snapshot);
    }

    return snapshot;
}
