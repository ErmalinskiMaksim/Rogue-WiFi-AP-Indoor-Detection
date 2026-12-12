#ifndef APPLICATION_LOGIC_H
#define APPLICATION_LOGIC_H

#include "PositioningEngine.h"
#include "Protocol.h"
#include "CommunicationQueue.h"

using MeasurementQueue = CommunicationQueue<MeasurementEnvelope>;

void analysis_worker(MeasurementQueue&, PositioningEngine&);

#endif
