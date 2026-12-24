#include "RogueDetectionEngine.h"
#include "ProfilerManager.h"
#include "SsidProfiler.h"

RogueDetectionEngine::RogueDetectionEngine(ApStatusQueueView out)
    : r_outputQueue(out)
{
    m_profilerManager.registerProfiler(std::make_unique<SsidProfiler>(), &StatisticsSnapshot::ssid_profile);
    // TODO
}

void RogueDetectionEngine::runPipeline(const MeasurementEnvelope& envelope) {
    m_generation++;
    //
    // m_dataSaver.save(envelope, m_generation);
    //
    auto stats = std::make_shared<StatisticsSnapshot>(m_profilerManager.process(envelope));
    // m_dataSaver.save(stats, m_generation);
    //
    auto findings = m_analyzerManager.analyze(stats, envelope);
    // m_dataSaver.save(findings, m_generation);
    //
    auto result = m_interpreter.interpret(findings);
    // m_dataSaver.save(result, m_generation);
    //
    r_outputQueue.get().push(std::move(result));
}
