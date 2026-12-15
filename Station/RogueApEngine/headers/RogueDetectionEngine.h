#ifndef ROGUE_DETECTION_ENGINE_H
#define ROGUE_DETECTION_ENGINE_H

#include "RogueAnalysis.h"
#include "AnalyzerManager.h"
#include "PositioningEngine.h"

class RogueDetectionEngine {
public:
    explicit RogueDetectionEngine(
        AnalyzerManager manager
    );
    //
    // std::vector<RogueAssessment> analyze(
    //     const ObservationManager& observations,
    //     const PositioningEngine& positioning,
    //     Timestamp now
    // );

private:
    AnalyzerManager m_analyzers;
    // RogueInterpreter m_interpreter;
};

#endif
