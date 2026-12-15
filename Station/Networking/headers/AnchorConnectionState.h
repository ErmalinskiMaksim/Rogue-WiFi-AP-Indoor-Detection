#ifndef ANCHOR_CONNECTION_STATE_H
#define ANCHOR_CONNECTION_STATE_H

#include "Common.h"
#include "CommunicationQueue.h"

enum class AnchorConnectionState : uint8_t {
    Connected = 0x00,
    Disconnected
};

struct AnchorConnectionMessage {
    Mac mac;
    AnchorConnectionState state;
};

using AnchorConnectionQueue = CommunicationQueue<AnchorConnectionMessage>;

#endif
