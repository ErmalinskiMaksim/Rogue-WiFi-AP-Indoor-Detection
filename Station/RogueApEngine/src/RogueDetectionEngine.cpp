#include "RogueDetectionEngine.h"

std::vector<RogueAssessment>
RogueDetectionEngine::analyze(
    const ObservationManager& observations,
    const PositioningEngine& positioning,
    Timestamp now)
{
    std::vector<RogueAssessment> results;

    for (const auto* ap : observations.getAllAccessPoints()) {

        APAnalysisContext context{
            .access_point = *ap,
            .positioning = positioning,
            .now = now
        };

        auto findings = m_analyzers.analyze(context);

        results.push_back(
            m_interpreter.interpret(
                ap->bssid,
                findings,
                now
            )
        );
    }

    return results;
}
