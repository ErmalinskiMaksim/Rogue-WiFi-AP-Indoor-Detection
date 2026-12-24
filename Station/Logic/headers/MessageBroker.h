#ifndef MESSAGE_BROKER_H
#define MESSAGE_BROKER_H

#include "ConsumerWakeup.h"
#include "AnchorConnectionState.h"
#include "Protocol.h"

#include <thread>

class MessageBroker {
public:
    MessageBroker(
        MeasurementQueue&      
        , AnchorConnectionQueue& 
        , MeasurementQueue&      
        , MeasurementQueue&      
        , AnchorConnectionQueue&
        , AnchorConnectionQueue&
    );

    ~MessageBroker();

    void start();
    void stop();

private:
    void consume(std::stop_token stop);

    // First end
    MeasurementQueue& r_input;
    AnchorConnectionQueue& r_metadataInput;

    // Second end
    MeasurementQueue& r_positioningOutput;
    MeasurementQueue& r_rogueOutput;

    AnchorConnectionQueue& r_positioningMetadataOutput;
    AnchorConnectionQueue& r_guiMetadataOutput;

    ConsumerWakeup* p_wakeup;
    // TODO: make a separate class
    std::jthread m_worker;
};

#endif
