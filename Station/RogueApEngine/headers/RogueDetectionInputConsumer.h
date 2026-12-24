#ifndef ROGUE_DETECTION_INPUT_CONSUMER_H
#define ROGUE_DETECTION_INPUT_CONSUMER_H

#include "CommunicationQueue.h"
#include "Protocol.h"
#include <functional>

class RogueDetectionEngine;

using RogueDetectionQueue = CommunicationQueue<MeasurementEnvelope>;
using RogueDetectionQueueView = std::reference_wrapper<RogueDetectionQueue>;
using RogueDetectionEngineView = std::reference_wrapper<RogueDetectionEngine>;

class RogueDetectionInputConsumer {
public:
    explicit RogueDetectionInputConsumer(
            RogueDetectionQueueView, RogueDetectionEngineView);

    void consume(std::stop_token);

private:
    RogueDetectionQueueView r_queue;
    RogueDetectionEngineView r_engine;
};

#endif
