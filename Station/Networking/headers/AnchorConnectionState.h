#ifndef ANCHOR_CONNECTION_STATE_H
#define ANCHOR_CONNECTION_STATE_H

#include "Common.h"
#include "CommunicationQueue.h"

enum class AnchorConnectionState : uint8_t {
    Connected = 0x00,
    Disconnected
};

struct AnchorConnectionMessage {
    AnchorId probe_id;
    AnchorConnectionState state;
};

using AnchorConnectionQueue = CommunicationQueue<AnchorConnectionMessage>;

#endif
