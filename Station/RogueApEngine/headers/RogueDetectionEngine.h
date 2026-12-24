#ifndef ROGUE_DETECTION_ENGINE_H
#define ROGUE_DETECTION_ENGINE_H

#include "AnalyzerManager.h"
#include "ApStatusEstimate.h"
#include "ProfilerManager.h"
#include "RogueInterpreter.h"

using ApStatusQueueView = std::reference_wrapper<ApStatusQueue>;

class RogueDetectionEngine {
public:
    explicit RogueDetectionEngine(ApStatusQueueView);

    void runPipeline(const MeasurementEnvelope&);

private:
    ProfilerManager m_profilerManager;
    AnalyzerManager m_analyzerManager;
    RogueInterpreter m_interpreter;

    ApStatusQueueView r_outputQueue;

    uint64_t m_generation;
};

#endif
