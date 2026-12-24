#ifndef IPROFILER_H
#define IPROFILER_H

#include "Protocol.h"
#include <type_traits>

class IProfiler {
public:
    virtual ~IProfiler() = default;

    virtual void process(const MeasurementEnvelope&) = 0;

    virtual void reset() = 0;
};

template<typename Snapshot>
class IProfilerWithSnapshot : public IProfiler {
public:
    virtual ~IProfilerWithSnapshot() = default;

    virtual Snapshot makeSnapshot() const = 0;
};

template<typename Profiler, typename Snapshot>
concept ProfilerWithSnapshot = std::is_base_of_v<IProfilerWithSnapshot<Snapshot>, Profiler>;

#endif // !IPROFILER_H
