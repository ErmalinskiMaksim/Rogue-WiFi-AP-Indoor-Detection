#ifndef LOGIC_ORCHESTRATOR_H
#define LOGIC_ORCHESTRATOR_H

#include "ConsumerWakeup.h"
#include "Worker.h"
#include "MessageBroker.h"

#include "GuiWorker.h"

#include "NetworkWorker.h"

#include "PositioningEngine.h"
#include "PositioningInputConsumer.h"

#include "RogueDetectionEngine.h"
#include "RogueDetectionInputConsumer.h"

class LogicOrchestrator {
    using PositioningWorker = 
    Worker<PositioningEngine, PositioningInputConsumer, ApPositionQueue, MeasurementQueue, AnchorConnectionQueue>;
    using RogueDetectionWorker = 
    Worker<RogueDetectionEngine, RogueDetectionInputConsumer, ApStatusQueue, MeasurementQueue>;
public:

    LogicOrchestrator(int, char**);

    int run();

    void stop();

private:
    /* Wakeups */
    ConsumerWakeup m_brokerWakeup;
    ConsumerWakeup m_positioningWakeup;

    /* Communication queues */
    /* GUI */
    AnchorConnectionQueue m_guiInConnQueue;
    ApPositionQueue m_guiInPosQueue;
    ApStatusQueue m_guiInStatusQueue;
    /* Net */
    MeasurementQueue m_netOutMeasQueue;
    AnchorConnectionQueue m_netOutConnQueue;
    /* Positioning */
    MeasurementQueue m_posInMeasQueue;
    AnchorConnectionQueue m_posInConnQueue;
    /* Rogue Detection */
    MeasurementQueue m_rogueInMeasQueue;

    /* Workers */
    GuiWorker m_gui;
    NetworkWorker m_network;
    PositioningWorker m_positioning;
    RogueDetectionWorker m_rogueDetection;
    MessageBroker m_broker;
};

#endif
