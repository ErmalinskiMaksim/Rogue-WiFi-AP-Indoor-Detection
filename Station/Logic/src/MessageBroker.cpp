#include "MessageBroker.h"

MessageBroker::MessageBroker(
        MeasurementQueue& input,
        AnchorConnectionQueue& metadataInput,
        MeasurementQueue& positioningOutput,
        MeasurementQueue& rogueOutput,
        AnchorConnectionQueue& positioningMetadataOutput,
        AnchorConnectionQueue& guiMetadataOutput
    )
    : r_input(input)
    , r_metadataInput(metadataInput)
    , r_positioningOutput(positioningOutput)
    , r_rogueOutput(rogueOutput)
    , r_positioningMetadataOutput(positioningMetadataOutput)
    , r_guiMetadataOutput(guiMetadataOutput)
{
    auto* wakeup = r_input.getWakeup();

    if (!wakeup || wakeup != r_metadataInput.getWakeup())
        throw std::invalid_argument("Invalid ConsumerWakeup");

    p_wakeup = wakeup;
}

MessageBroker::~MessageBroker() {
    stop();
}

void MessageBroker::start() {
    if (m_worker.joinable())
        return;

    m_worker = std::jthread(
        [this](std::stop_token stop) {
            consume(stop);
        }
    );
}

void MessageBroker::stop() {
    if (!m_worker.joinable())
        return;

    m_worker.request_stop();
    p_wakeup->notify();

    m_worker.join();
}
void MessageBroker::consume(std::stop_token stop) {
    static constexpr size_t MEASUREMENT_BUDGET = 50;
    static constexpr size_t METADATA_BUDGET = 10;

    while (!stop.stop_requested()) {
        auto generation = p_wakeup->generation();

        bool metadataProcessed = processQueue(
            r_metadataInput,
            [this](const auto& message) {
                r_positioningMetadataOutput.push(message);
                r_guiMetadataOutput.push(message);
            },
            METADATA_BUDGET
        );

        bool measurementsProcessed = processQueue(
            r_input,
            [this](const auto& message) {
                r_positioningOutput.push(message);
                r_rogueOutput.push(message);
            },
            MEASUREMENT_BUDGET
        );

        if (!metadataProcessed && !measurementsProcessed)
            p_wakeup->wait(generation, stop);
    }
}
