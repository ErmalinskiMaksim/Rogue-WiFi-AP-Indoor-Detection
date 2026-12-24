#ifndef DATABASE_H
#define DATABASE_H

#include "Protocol.h"
#include "IAnalyzer.h"
#include <filesystem>
#include <memory>
#include <span>
#include <string_view>

using MeasurementRecord = const MeasurementEnvelope&;
using MeasurementRecordList = std::span<const MeasurementEnvelope>;

class Database {
public:
    explicit Database(const std::filesystem::path& path);

    ~Database();

    Database(Database&&) noexcept;
    Database& operator=(Database&&) noexcept;

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    void saveMeasurement(ObservationId, MeasurementRecord);
    void saveMeasurements(ObservationId, MeasurementRecordList);

    void saveInput(AnalysisId, const InitialStatisticsRecord&);

    void save_analyzer(AnalysisId analysis_id,
        const AnalyzerRecord& analyzer
    );

    void save_final_analysis(
        AnalysisId analysis_id,
        const FinalAnalysisRecord& result
    );

    void complete_analysis(AnalysisId analysis_id);

    void fail_analysis(
        AnalysisId analysis_id,
        std::string_view error
    );

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

#endif
