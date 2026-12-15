#ifndef ANALYZER_MANAGER_H
#define ANALYZER_MANAGER_H

#include "RogueAnalysis.h"

class AnalyzerManager {
public:
    void registerAnalyzer(std::unique_ptr<IAnalyzer> analyzer);

    std::vector<AnalyzerFinding> analyze(const AnalysisInput& context) const;

private:
    std::vector<std::unique_ptr<IAnalyzer>> m_analyzers;
};

#endif
