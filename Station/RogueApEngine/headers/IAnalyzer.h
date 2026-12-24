#ifndef IANALYZER_H
#define IANALYZER_H

#include "StatisticsSnapshot.h"

class IAnalyzer {
public:
    virtual ~IAnalyzer() = default;

    virtual void process(StatisticsSnapshotPtr, const MeasurementEnvelope&) const = 0;
};

template<typename Finding>
class IAnalyzerWithFinding : public IAnalyzer {
public:
    virtual ~IAnalyzerWithFinding() = default;

    virtual Finding makeFinding() const = 0;
};

template<typename Analyzer, typename Finding>
concept AnalyzerWithFinding = std::is_base_of_v<IAnalyzerWithFinding<Finding>, Analyzer>;

#endif
