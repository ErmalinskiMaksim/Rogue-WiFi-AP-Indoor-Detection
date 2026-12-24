#ifndef GUI_TYPES_H
#define GUI_TYPES_H 

#include "PositionEstimate.h"
#include "ApStatusEstimate.h"
#include "AnchorConnectionState.h"

#include <QPointF>

using GuiApID = uint64_t;

struct GuiApPosition {
    PositionEstimate estimate;
    GuiApID id;
};

struct GuiApStatus {
    ApStatusEstimate estimate;
    GuiApID id;
};

struct GuiAnchorConnection {
    AnchorId id;
    AnchorConnectionState state;
};

struct GuiAnchor {
    AnchorId id;
    QPointF position;
    AnchorConnectionState state;
    bool selected = false;
};

struct GuiAp {
    GuiApID id;
    QPointF position;
    bool selected = false;
};

using GuiAnchorList = std::vector<GuiAnchor>;
using GuiApList = std::vector<GuiAp>;

#endif
