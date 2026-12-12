#ifndef APCLASSIFIER_H
#define APCLASSIFIER_H

#include "Common.h"
#include <vector>

enum class AnalyzerType {
    Database,
    Security,
    EvilTwin,
    Spatial,
    Behavioral
};

enum class FindingSeverity {
    Info,
    Low,
    Medium,
    High,
    Critical
};

struct AnalyzerFinding {
    AnalyzerType analyzer;

    FindingSeverity severity;

    double confidence{};

    std::string description;

    std::vector<std::string> evidence;
};




class IAPAnalyzer {
public:
    virtual ~IAPAnalyzer() = default;

    virtual AnalyzerType type() const noexcept = 0;

    virtual std::vector<AnalyzerFinding> analyze(
        const AccessPointRecord& ap,
        Timestamp now
    ) = 0;
};

struct APAnalysisResult {
    Mac bssid;

    Timestamp timestamp;

    std::vector<AnalyzerFinding> findings;

    RogueAssessment assessment;
};

struct ApMetadata {
    Mac bssid{};
    std::string ssid;

    uint8_t primary_channel{};
    int8_t secondary_channel{};
    uint8_t authmode{};

    Timestamp last_seen;
};

struct DetectionEvidence {
    std::string detector;
    double score{};       // 0-100
    double confidence{};  // 0-1
    std::string reason;
};

enum class RogueRisk {
    Normal,
    Suspicious,
    High,
    LikelyRogue
};

struct RogueApAssessment {
    Mac bssid{};

    std::string ssid;

    double risk_score{};
    RogueRisk risk{RogueRisk::Normal};

    std::vector<DetectionEvidence> evidence;

    Timestamp timestamp;
};

#endif
