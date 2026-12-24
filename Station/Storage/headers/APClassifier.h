#ifndef APCLASSIFIER_H
#define APCLASSIFIER_H

#include "Common.h"
#include <vector>

// struct AnalyzerFinding {
//     AnalyzerType analyzer;
//
//     FindingSeverity severity;
//
//     double confidence{};
//
//     std::string description;
//
//     std::vector<std::string> evidence;
// };
//



// class IAPAnalyzer {
// public:
//     virtual ~IAPAnalyzer() = default;
//
//     virtual AnalyzerType type() const noexcept = 0;
//
//     virtual std::vector<AnalyzerFinding> analyze(
//         const AccessPointRecord& ap,
//         Timestamp now
//     ) = 0;
// };
//
// struct APAnalysisResult {
//     Mac bssid;
//
//     Timestamp timestamp;
//
//     std::vector<AnalyzerFinding> findings;
//
//     RogueAssessment assessment;
// };

struct DetectionEvidence {
    std::string detector;
    double score{};       // 0-100
    double confidence{};  // 0-1
    std::string reason;
};


#endif
