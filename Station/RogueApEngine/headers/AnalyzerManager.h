#ifndef ANALYZER_MANAGER_H
#define ANALYZER_MANAGER_H

#include "IAnalyzer.h"
#include "AnalyzerFindings.h"
#include <functional>

template<typename Analyzer, typename Findings>
struct AnalyzerRegistration {
    Analyzer analyzer;

    Findings findings() const {
        return analyzer.makeFindings();
    }
};

class AnalyzerManager {
    using AnalyzerFindingsExtractor 
        = std::function<void(IAnalyzer&, AnalyzerFindings&)>;
    
    struct AnalyzerEntry {
        std::unique_ptr<IAnalyzer> analyzer;

        AnalyzerFindingsExtractor capture;
    };
public:
    template<typename Finding, AnalyzerWithFinding<Finding> Analyzer>
    void registerAnalyzer(std::unique_ptr<Analyzer> analyzer,
        Finding AnalyzerFindings::* destination) {

        AnalyzerEntry entry;

        entry.analyzer = std::move(analyzer);

        entry.capture = [destination](IAnalyzer& base, AnalyzerFindings& finding) {
            auto& typed = static_cast<Analyzer&>(base);

            finding.*destination = typed.makeFinding();
        };

        m_analyzers.push_back(std::move(entry));
    }

    AnalyzerFindings analyze(StatisticsSnapshotPtr, const MeasurementEnvelope&);

private:

    AnalyzerFindings createFinding();

    std::vector<AnalyzerEntry> m_analyzers;

    uint64_t m_generation; // TODO: maybe remove
};

#endif
