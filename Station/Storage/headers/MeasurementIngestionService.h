#ifndef MEASUREMENT_INGESTION_SERVICE_H
#define MEASUREMENT_INGESTION_SERVICE_H

#include "MeasurementRepository.h"
#include "MeasurementValidator.h"
#include <future>
#include <thread>
#include <deque>

struct IngestionResult {
    MeasurementId id{};
    bool dispatch_enqueued{};
    std::string_view dispatch_error;
};

using IngestionOutcome =
    std::expected<IngestionResult, std::string>;

class MeasurementIngestionService {
public:
    MeasurementIngestionService(
        IMeasurementValidator&,
        IMeasurementRepository&,
        IMeasurementDispatcher&
    );

    ~MeasurementIngestionService();

    MeasurementIngestionService(
        const MeasurementIngestionService&
    ) = delete;

    MeasurementIngestionService& operator=(
        const MeasurementIngestionService&
    ) = delete;

    std::future<IngestionOutcome> ingest(MeasurementEnvelope);
private:
    struct Task {
        MeasurementEnvelope envelope;
        std::promise<IngestionOutcome> promise{};
    };

    void workerLoop();
    
    void process(Task& task);

    IMeasurementValidator& m_validator;
    IMeasurementRepository& m_repository;
    IMeasurementDispatcher& m_dispatcher;

    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::deque<Task> m_queue;
    bool m_stopping{false};

    std::jthread m_worker;
};

#endif // !MEASUREMENT_INGESTION_SERVICE_H
