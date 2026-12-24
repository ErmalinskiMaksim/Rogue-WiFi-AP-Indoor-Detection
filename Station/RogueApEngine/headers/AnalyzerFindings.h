#ifndef ANALYZER_FINDINGS_H
#define ANALYZER_FINDINGS_H

#include "Common.h"

struct AnalyzerFindings {
    
    uint64_t generation;
    WallTimestamp created_at;
    // TODO
    // IdentityAnalyzerFindings
    // SecurityAnalyzerFindings
    // RfAnalyzerFindings
    // ManagementAnalyzerFindings
};

#endif
