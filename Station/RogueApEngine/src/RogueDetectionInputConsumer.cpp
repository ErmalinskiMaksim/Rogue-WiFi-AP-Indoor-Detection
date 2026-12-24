#include "RogueDetectionInputConsumer.h"
#include "RogueDetectionEngine.h"

RogueDetectionInputConsumer::RogueDetectionInputConsumer(
        RogueDetectionQueueView q, RogueDetectionEngineView e)
    : r_queue{q}
    , r_engine{e}
{}

void RogueDetectionInputConsumer::consume(std::stop_token stop) {
    while (auto measurement = r_queue.get().waitPop(stop)) {
        r_engine.get().runPipeline(*measurement);
    }
}
