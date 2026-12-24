#include "LogicOrchestrator.h"

constexpr unsigned short PORT = 6767;

LogicOrchestrator::LogicOrchestrator(int argc, char** argv)
    : m_guiInConnQueue()
    , m_guiInPosQueue()
    , m_guiInStatusQueue()

    , m_netOutMeasQueue(&m_brokerWakeup)
    , m_netOutConnQueue(&m_brokerWakeup)

    , m_posInMeasQueue(&m_positioningWakeup)
    , m_posInConnQueue(&m_positioningWakeup)

    , m_rogueInMeasQueue()

    , m_gui(
        m_guiInConnQueue
        , m_guiInPosQueue
        , m_guiInStatusQueue
        , argc
        , argv
    )
    , m_network(
        PORT
        , m_netOutMeasQueue
        , m_netOutConnQueue
    )

    , m_positioning(
        m_guiInPosQueue
        , m_posInMeasQueue
        , m_posInConnQueue
    )

    , m_rogueDetection(
        m_guiInStatusQueue
        , m_rogueInMeasQueue
    )

    , m_broker(
        m_netOutMeasQueue
        , m_netOutConnQueue
        , m_posInMeasQueue
        , m_rogueInMeasQueue
        , m_posInConnQueue
        , m_guiInConnQueue
    )
{}

int LogicOrchestrator::run() {
    m_network.start();
    m_positioning.start();
    m_rogueDetection.start();
    m_broker.start();

    auto result = m_gui.run();

    stop();

    return result;
}

void LogicOrchestrator::stop() {
    m_network.stop();

    m_broker.stop();

    m_positioning.stop();
    m_rogueDetection.stop();
}
