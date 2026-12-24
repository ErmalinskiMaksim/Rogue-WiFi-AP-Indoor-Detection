#include "NetworkWorker.h"

NetworkWorker::NetworkWorker(
    unsigned short port,
    MeasurementQueue& dataOutput,
    AnchorConnectionQueue& metadataOutput
)
    : m_workGuard(asio::make_work_guard(m_ioc))
    , m_signals(m_ioc, SIGINT, SIGTERM)
    , m_station(
        m_ioc,
        port,
        Error{},
        std::ref(dataOutput),
        std::ref(metadataOutput)
    )
{}

void NetworkWorker::start() {
    if (m_thread.joinable())
        return;

    m_station.start();

    // TODO: move to Logic Orchestrator
    m_signals.async_wait(
        [this](const Error& ec, int) {
            if (ec)
                return;
            requestStop();
        }
    );

    m_thread = std::jthread([this] {
        m_ioc.run();
    });
}

void NetworkWorker::requestStop() {
    m_station.stop();
    m_signals.cancel();
    m_workGuard.reset();
}

void NetworkWorker::stop() {
    if (!m_thread.joinable())
        return;

    m_station.stop();

    m_workGuard.reset();

    m_thread.join();
}
