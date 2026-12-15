#ifndef GUI_ENGINE_H
#define GUI_ENGINE_H 

#include "GuiInputConsumer.h"
#include "GuiStateMachine.h"

class QTimer;
class QStackedWidget;

class Gui : public QWidget {
    Q_OBJECT

public:
    explicit Gui(ApPositionQueue&, ApStatusQueue&, AnchorConnectionQueue&
            ,QWidget* parent = nullptr);
    virtual ~Gui() = default;

private slots:
    void processIncomingMessages();
    void enterSteadyState(const GuiConfigModel::Config& config);

private:
    enum class State {
        Configuration,
        Steady
    } m_state = State::Configuration;

    QTimer* m_timer;
    QStackedWidget* m_stack;

    GuiModel m_model;
    GuiConfigModel m_configModel;
    GuiConsumer m_consumer;

    ConfigurationStateWidget* m_configWidget;
    SteadyStateWidget* m_steadyWidget;
};

#endif 

