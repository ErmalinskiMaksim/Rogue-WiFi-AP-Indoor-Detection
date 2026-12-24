#include "AnalyzerManager.h"

AnalyzerFindings  AnalyzerManager::analyze(StatisticsSnapshotPtr stats, const MeasurementEnvelope& raw) {
    for (auto& analyzer : m_analyzers) {
        analyzer.analyzer->process(stats, raw);
    }

    return createFinding();
}

AnalyzerFindings AnalyzerManager::createFinding() {
    AnalyzerFindings findings{};

    findings.generation = ++m_generation;
    findings.created_at = SystemClock::now();

    for (auto& entry : m_analyzers) {
        entry.capture(*entry.analyzer, findings);
    }

    return findings;
}
