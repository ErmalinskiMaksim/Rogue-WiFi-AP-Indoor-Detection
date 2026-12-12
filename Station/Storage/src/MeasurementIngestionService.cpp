#include "MeasurementIngestionService.h"

MeasurementIngestionService::MeasurementIngestionService(
    IMeasurementValidator& validator,
    IMeasurementRepository& repository,
    IMeasurementDispatcher& dispatcher
)
    : m_validator(validator),
      m_repository(repository),
      m_dispatcher(dispatcher),
      m_worker([this] { workerLoop(); })
{
}

MeasurementIngestionService::~MeasurementIngestionService()
{
    {
        std::lock_guard lock(m_mutex);
        m_stopping = true;
    }

    m_cv.notify_one();
}

std::future<IngestionOutcome> MeasurementIngestionService::ingest(
    MeasurementEnvelope envelope
)
{
    Task task{
        .envelope = std::move(envelope)
    };

    auto future = task.promise.get_future();

    {
        std::lock_guard lock(m_mutex);

        if (m_stopping) {
            task.promise.set_value(
                std::unexpected(
                    "Ingestion service is stopping"
                )
            );

            return future;
        }

        m_queue.push_back(std::move(task));
    }

    m_cv.notify_one();
    return future;
}

void MeasurementIngestionService::workerLoop()
{
    while (true) {
        Task task;

        {
            std::unique_lock lock(m_mutex);

            m_cv.wait(lock, [this] {
                return m_stopping || !m_queue.empty();
            });

            if (m_queue.empty() && m_stopping) {
                return;
            }

            task = std::move(m_queue.front());
            m_queue.pop_front();
        }

        process(task);
    }
}

void MeasurementIngestionService::process(Task& task)
{
    try {
        const auto validation =
            m_validator.validate(task.envelope);

        if (!validation.valid) {
            task.promise.set_value(
                std::unexpected(
                    "Validation failed: " + validation.error
                )
            );
            return;
        }

        const MeasurementId id =
            m_repository.save(task.envelope);

        StoredMeasurement stored{
            .id = id,
            .envelope = std::move(task.envelope)
        };

        auto dispatch_result =
            m_dispatcher.enqueue(std::move(stored));

        if (!dispatch_result) {
            task.promise.set_value(
                IngestionResult{
                    .id = id,
                    .dispatch_enqueued = false,
                    .dispatch_error = dispatch_result.error()
                }
            );
            return;
        }

        task.promise.set_value(
            IngestionResult{
                .id = id,
                .dispatch_enqueued = true,
                .dispatch_error = "No error"
            }
        );
    }
    catch (const std::exception& e) {
        task.promise.set_value(
            std::unexpected(
                std::string("Ingestion failed: ") + e.what()
            )
        );
    }
    catch (...) {
        task.promise.set_value(
            std::unexpected("Unknown ingestion failure")
        );
    }
}
