#include "GuiInputConsumer.h"

GuiConsumer::GuiConsumer(
        ApPositionQueueView posQueue
        , ApStatusQueueView statusQueue
        , AnchorConnectionQueueView connQueue
        , GuiModelView model
        , GuiConfigModelView cfgModel)
    : m_positionQueue{posQueue}
    , m_statusQueue{statusQueue}
    , m_connectionQueue{connQueue}
    , m_model{model}
    , m_cfgModel{cfgModel}
{}

bool GuiConsumer::processMessages() {
    static constexpr size_t CONNECTION_QUEUE_BUDGET = 20;
    static constexpr size_t POSITION_QUEUE_BUDGET = 20;
    static constexpr size_t STATUS_QUEUE_BUDGET = 20;

    bool anyProcessed = false;

    anyProcessed |= processQueue(m_connectionQueue.get()
        , [this](const auto& msg) { processConnection(msg); }
        , CONNECTION_QUEUE_BUDGET
    );

    anyProcessed |= processQueue(m_positionQueue.get()
        , [this](const auto& msg) { processPosition(msg); }
        , POSITION_QUEUE_BUDGET
    );

    anyProcessed |= processQueue(m_statusQueue.get()
        , [this](const auto& msg) { processStatus(msg); }
        , STATUS_QUEUE_BUDGET
    );

    return anyProcessed;
}

void GuiConsumer::processPosition(const PositionEstimate& pos) {
    m_model.get().updatePosition(GuiApPosition { 
        .estimate = pos,
        .id = createIdFromMac<GuiApID>(pos.bssid)
    });
}

void GuiConsumer::processStatus(const ApStatusEstimate& status) {

    m_model.get().updateStatus(GuiApStatus { 
        .estimate = status,
        .id = createIdFromMac<GuiApID>(status.bssid)
    });
}

void GuiConsumer::processConnection(const AnchorConnectionMessage& connection) {
    m_cfgModel.get()
        .updateAnchorConnection(connection.probe_id, connection.state);
}

