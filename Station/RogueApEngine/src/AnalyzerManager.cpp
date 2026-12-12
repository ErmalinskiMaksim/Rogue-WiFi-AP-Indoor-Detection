#include "AnalyzerManager.h"

void AnalyzerManager::registerAnalyzer(
    std::unique_ptr<IAPAnalyzer> analyzer)
{
    if (!analyzer)
        throw std::invalid_argument("Null analyzer");

    const auto type = analyzer->type();

    const auto duplicate = std::find_if(
        m_analyzers.begin(),
        m_analyzers.end(),
        [type](const auto& existing) {
            return existing->type() == type;
        }
    );

    if (duplicate != m_analyzers.end())
        throw std::invalid_argument("Duplicate analyzer");

    m_analyzers.push_back(std::move(analyzer));
}

std::vector<AnalyzerFinding> AnalyzerManager::analyze(
    const APAnalysisContext& context) const
{
    std::vector<AnalyzerFinding> findings;

    for (const auto& analyzer : m_analyzers) {
        auto results = analyzer->analyze(context);

        findings.insert(
            findings.end(),
            std::make_move_iterator(results.begin()),
            std::make_move_iterator(results.end())
        );
    }

    return findings;
}
