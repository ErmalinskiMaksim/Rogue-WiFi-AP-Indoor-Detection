#ifndef ANALYZER_MANAGER_H
#define ANALYZER_MANAGER_H

#include "RogueAnalysis.h"

class AnalyzerManager {
public:
    void registerAnalyzer(
        std::unique_ptr<IAPAnalyzer> analyzer
    );

    std::vector<AnalyzerFinding> analyze(
        const APAnalysisContext& context
    ) const;

private:
    std::vector<std::unique_ptr<IAPAnalyzer>> m_analyzers;
};

#endif
