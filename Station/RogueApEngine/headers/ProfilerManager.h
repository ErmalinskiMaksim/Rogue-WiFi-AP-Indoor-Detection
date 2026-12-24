#ifndef PROFILER_MANAGER_H
#define PROFILER_MANAGER_H

#include "IProfiler.h"
#include "StatisticsSnapshot.h"

#include <functional>

template<typename Profiler, typename Snapshot>
struct ProfilerRegistration {
    Profiler profiler;

    Snapshot snapshot() const {
        return profiler.makeSnapshot();
    }
};

class ProfilerManager {
    using ProfilerSnapshotExtractor 
        = std::function<void(IProfiler&, StatisticsSnapshot&)>;

    struct ProfileEntry {
        std::unique_ptr<IProfiler> profiler;

        ProfilerSnapshotExtractor capture;
    };
public:

    template<typename Snapshot, ProfilerWithSnapshot<Snapshot> Profiler>
    void registerProfiler(std::unique_ptr<Profiler> profiler,
        Snapshot StatisticsSnapshot::* destination) {

        ProfileEntry entry;

        entry.profiler = std::move(profiler);

        entry.capture = [destination](IProfiler& base,StatisticsSnapshot& snapshot) {
            auto& typed = static_cast<Profiler&>(base);

            snapshot.*destination = typed.makeSnapshot();
        };

        m_profilers.push_back(std::move(entry));
    }

    StatisticsSnapshot process(const MeasurementEnvelope&);

    void reset();

private:

    StatisticsSnapshot createSnapshot();

    std::vector<ProfileEntry> m_profilers;
    uint64_t m_generation;
};
    
#endif
