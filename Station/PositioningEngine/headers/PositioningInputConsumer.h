#ifndef POSITIONING_INPUT_CONSUMER_H
#define POSITIONING_INPUT_CONSUMER_H

#include "AnchorConnectionState.h"
#include "CommunicationQueue.h"
#include "Protocol.h"
#include <functional>

class PositioningEngine;

using PositioningQueue = CommunicationQueue<MeasurementEnvelope>;
using PositioningDataQueueView = std::reference_wrapper<PositioningQueue>;
using PositioningEngineView = std::reference_wrapper<PositioningEngine>;
using PositioningAnchorQueueView = std::reference_wrapper<AnchorConnectionQueue>;

class PositioningInputConsumer {
public:
    explicit PositioningInputConsumer(
            PositioningDataQueueView, PositioningAnchorQueueView, PositioningEngineView);

    void consume(std::stop_token);

private:

    void processMeasurement(const MeasurementEnvelope&);
    void processAnchor(AnchorConnectionMessage);

    PositioningDataQueueView r_dataQueue;
    PositioningAnchorQueueView r_anchorQueue;
    PositioningEngineView r_engine;

    ConsumerWakeup* p_wakeup;
};

#endif
