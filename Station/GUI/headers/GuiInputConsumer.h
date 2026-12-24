#ifndef GUI_INPUT_CONSUMER_H
#define GUI_INPUT_CONSUMER_H

#include "AnchorConnectionState.h"
#include "GuiConfigModel.h"
#include "GuiModel.h"
#include <functional>

class GuiConsumer {
    using ApPositionQueueView = std::reference_wrapper<ApPositionQueue>;
    using ApStatusQueueView = std::reference_wrapper<ApStatusQueue>;
    using AnchorConnectionQueueView = std::reference_wrapper<AnchorConnectionQueue>;
    using GuiModelView = std::reference_wrapper<GuiModel>;
    using GuiConfigModelView = std::reference_wrapper<GuiConfigModel>;
public:
    GuiConsumer(ApPositionQueueView, ApStatusQueueView, AnchorConnectionQueueView
            , GuiModelView, GuiConfigModelView);

    bool processMessages();

private:
    void processPosition(const PositionEstimate&);
    void processStatus(const ApStatusEstimate&);
    void processConnection(const AnchorConnectionMessage&);

    ApPositionQueueView m_positionQueue;
    ApStatusQueueView m_statusQueue;
    AnchorConnectionQueueView m_connectionQueue;

    GuiModelView m_model;
    GuiConfigModelView m_cfgModel;
};

#endif // !GUI_INPUT_CONSUMER_H
